"""Tests for the native Linux build tooling (port/linux, tools/linux_*.py)."""

import json
import re
import shutil
import subprocess
import sys
from pathlib import Path

import pytest

from tools import linux_build, linux_link_check, linux_msvc_semantics


# ---------- MSVC semantics header


def test_strip_cplusplus_keeps_c_branches_only():
    text = "\n".join([
        "a",
        "#ifdef __cplusplus", "cpp1", "#else", "c1", "#endif",
        "#if FOO", "b", "#else", "c", "#endif",
        "#ifndef __cplusplus", "c2", "#else", "cpp2", "#endif",
        "#if defined(__cplusplus)", "cpp3", "#if X", "cpp4", "#endif", "#endif",
        "#ifdef _WIN64", "win64", "#endif",
        "end",
    ])
    assert linux_msvc_semantics.strip_cplusplus(text).split() == ["a", "c1", "b", "c", "c2", "end"]


def write(path: Path, text: str) -> Path:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="latin-1")
    return path


def test_scan_finds_prototype_scope_tags_and_inline_functions(tmp_path):
    header = write(tmp_path / "a.h", """
        struct location;
        void f(struct scenario *s, union color *c);
        /* struct commented_out */
        __inline long prototyped(long x) { return x; }
        __inline long private_helper(long x) { return x; }
        long prototyped(long x);
        #ifdef __cplusplus
        __inline long cpp_only(long x) { return x; }
        #endif
    """)
    files = [header]
    tags = linux_msvc_semantics.scan_tags(files)
    assert tags == {"location": {"struct"}, "scenario": {"struct"}, "color": {"union"}}
    assert linux_msvc_semantics.scan_inline_functions(files, all_inlines=False) == {"prototyped"}
    assert linux_msvc_semantics.scan_inline_functions(files, all_inlines=True) == {
        "prototyped", "private_helper",
    }


def test_render_skips_tags_used_as_both_struct_and_union():
    text = linux_msvc_semantics.render(
        {"a": {"struct"}, "b": {"union"}, "mixed": {"struct", "union"}}, {"f"}
    )
    assert "struct a;" in text
    assert "union b;" in text
    assert "mixed" not in text
    assert "#pragma weak f" in text


# ---------- Xbox SDK declarations (port/include/xdk)


XDK_INCLUDE = Path(__file__).resolve().parent.parent / "port" / "include" / "xdk"


def test_xdk_headers_use_the_sdk_spellings():
    # each port gives the SDK's keywords and names its own meaning (its
    # prefix header), so none of one port's must be written into them
    for header in sorted(XDK_INCLUDE.glob("*.h")):
        text = re.sub(r"/\*.*?\*/", "", header.read_text(encoding="utf-8"), flags=re.S)
        assert "__attribute__" not in text, header.name
        assert not re.findall(r"\bhalo_\w+", text), header.name


@pytest.mark.skipif(shutil.which("clang") is None, reason="clang is needed to compile the headers")
def test_xdk_headers_compile_for_the_game(tmp_path):
    root = XDK_INCLUDE.parent.parent.parent
    source = write(tmp_path / "unit.c", "".join(
        f"#include <{name}>\n" for name in ("xtl.h", "xbdm.h", "xkbd.h", "d3d8perf.h")
    ))
    flags = [flag for flag in linux_build.LINUX_ABI_FLAGS + linux_build.GAME_FLAGS if flag != "-w"]
    for defines in ([], ["-DDEBUG_KEYBOARD"], ["-DNOD3D", "-DNODSOUND"]):
        subprocess.run(
            ["clang", *flags, *defines, "-Werror", "-fsyntax-only",
             "-include", str(root / "port/linux/include/halo_linux_prefix.h"),
             "-I", str(root / "port/linux/include"), "-idirafter", str(XDK_INCLUDE), str(source)],
            check=True,
        )


def pdb_writer():
    """An xdk_headers Writer over an empty type table: basic types only."""
    from tools import pdb200_types, xdk_headers
    pdb = object.__new__(pdb200_types.Pdb)
    pdb.types, pdb.aggregates = {}, {}
    return xdk_headers, xdk_headers.Writer(pdb)


def test_xdk_headers_regroups_anonymous_members():
    # the PDB lists an anonymous structure's or union's members in their
    # container, at their offsets
    xdk_headers, writer = pdb_writer()
    member = xdk_headers.Member
    ulong, int64 = 0x22, 0x13
    union = writer.render(writer.group(
        [member("LowPart", ulong, 0), member("HighPart", ulong, 4), member("QuadPart", int64, 0)], True), "", "u")
    assert union == ["struct {", "    unsigned long LowPart;", "    unsigned long HighPart;", "};",
                     "__int64 QuadPart;"]
    structure = writer.render(writer.group(
        [member("Tag", ulong, 0), member("Low", ulong, 4), member("High", ulong, 8),
         member("Whole", int64, 4), member("After", ulong, 12)], False), "", "s")
    assert structure == ["unsigned long Tag;", "union {", "    struct {", "        unsigned long Low;",
                         "        unsigned long High;", "    };", "    __int64 Whole;", "};",
                         "unsigned long After;"]


# ---------- weak reference link check


@pytest.mark.skipif(shutil.which("clang") is None or shutil.which("nm") is None,
                    reason="clang and nm are needed to build test objects")
def test_link_check_rejects_undefined_weak_references(tmp_path):
    def compile_object(name: str, text: str) -> Path:
        source = write(tmp_path / f"{name}.c", text)
        output = tmp_path / f"{name}.o"
        subprocess.run(["clang", "-c", "-o", str(output), str(source)], check=True)
        return output

    caller = compile_object("caller", "#pragma weak helper\nint helper(int);\nint call(void) { return helper(1); }\n")
    local = compile_object("local", "static int helper(int x) { return x; }\nint use(void) { return helper(2); }\n")
    provider = compile_object("provider", "#pragma weak helper\nint helper(int x) { return x; }\n")

    def check(*objects: Path) -> int:
        response = write(tmp_path / "objects.rsp", "\n".join(f"'{o}'" for o in objects))
        return subprocess.run(
            [sys.executable, linux_link_check.__file__, str(response)], capture_output=True
        ).returncode

    # a file-local copy elsewhere does not satisfy the reference
    assert check(caller, local) == 1
    assert check(caller, local, provider) == 0


# ---------- game sources


def test_game_sources_are_the_manifests_game_set(tmp_path, monkeypatch):
    # (the module manifest's game set, tools/modules.txt: what port.json's
    # exclude leaves out is its unbuilt set, and no header)
    root = Path(__file__).resolve().parent.parent
    monkeypatch.chdir(root)
    config = json.loads((root / "port/linux/port.json").read_text())
    sources = linux_build.game_sources(config)
    assert sources and sources == sorted(sources)
    assert all(source.suffix == ".c" and source.parts[0] == "source" for source in sources)
    assert not {source.as_posix() for source in sources} & set(config["game"]["exclude"])
    config = {"game": {"root": "source", "exclude": ["source/zlib/example.c"],
                       "defines": ["DEBUG"], "include_dirs": ["source", "source/saved games"]}}
    assert linux_build.game_defines_and_includes(config) == '-DDEBUG -Isource -I"source/saved games"'


# ---------- menus (port/assets/menus)


MENUS = Path(__file__).resolve().parent.parent / "port/assets/menus"
MENU_ATTRIBUTES = {
    "menus": set(),
    "bitmap": {"name", "width", "height", "frames", "platform"},
    "frame": {"png", "map", "index", "width", "height", "x", "y", "platform"},
    "strings": {"name", "platform"},
    "string": {"text", "platform"},
    "widget": {"name", "type", "controller", "flags", "bitmap", "text", "strings", "values", "setting", "font",
               "color", "align", "description", "string_list", "list_flags", "text_flags", "header_bitmap",
               "footer_bitmap", "header_bounds", "footer_bounds", "child_controller", "x", "y", "left", "top",
               "width", "height", "text_x", "text_y", "auto_close", "auto_close_fade", "string_index", "platform"},
    "child": {"widget", "controller", "x", "y", "platform"},
    "on": {"event", "run", "script", "open", "replace", "close", "widget", "focus", "reload", "sound", "otherwise",
           "label", "back", "branch", "platform"},
    "data": {"input", "platform"},
    "conditional": {"widget", "if_failed", "platform"},
    "replace": {"search", "function", "platform"},
}


def c_strings(path: Path, start: str, end: str) -> list:
    """the string literals of a C file between two markers"""
    text = path.read_text(encoding="latin-1")
    text = text[text.index(start):]
    return re.findall(r'"([^"\\]*)"', text[:text.index(end)])


# menu_files.c's attributes read as whole numbers (its tables' { name, NULL, &long })
MENU_INTEGER_ATTRIBUTES = {"auto_close", "auto_close_fade", "height", "index", "left", "string_index", "text_x",
                           "text_y", "top", "width", "x", "y"}


def test_menus_are_well_formed():
    """What port/common/ui/host/menu_files.c and port/linux/game/menu_tags.c check
    when the game loads them, but the map's own names (paths with backslashes),
    which only the map has."""
    import json
    import xml.etree.ElementTree as ElementTree

    root = MENUS.parent.parent.parent
    tags = root / "port/linux/game/menu_tags.c"
    events = c_strings(tags, "event_names[] =", "};")
    flags = c_strings(tags, "widget_flag_names[] =", "};")
    functions = set(c_strings(root / "source/interface/ui_widget_event_handler_functions.c", '\t{\n\t\t"NULL",', "}"))
    functions |= set(c_strings(tags, "port_function_names[] =", "};"))
    inputs = set(c_strings(tags, "game_data_input_names[] =", "};"))
    inputs |= set(c_strings(tags, "port_game_data_input_names[] =", "};"))
    listed = json.loads((MENUS / "menus.json").read_text())["files"]
    files = sorted(MENUS.rglob("*.xml"))
    assert sorted(path.relative_to(MENUS).as_posix() for path in files) == \
        sorted(name for name in listed if name.endswith(".xml"))
    widgets, bitmaps, strings, references = {}, {}, {}, []
    for path in files:
        tree = ElementTree.parse(path)
        assert tree.getroot().tag == "menus", path
        for element in tree.getroot().iter():
            where = f"{path.name}: <{element.tag} {element.get('name', '')}>"
            assert element.tag in MENU_ATTRIBUTES, where
            assert set(element.attrib) <= MENU_ATTRIBUTES[element.tag], where
            # (the platforms it is on, separated by spaces: menu_files.c)
            if element.get("platform") is not None:
                names = element.get("platform").split(" ")
                assert names and set(names) <= {"desktop", "android", "switch", "console", "x360", "wiiu"}, where
            # (menu_files.c's whole numbers, which the tags keep in shorts,
            # its true/false attributes, and no text but whitespace outside
            # <string>s)
            for attribute in MENU_INTEGER_ATTRIBUTES & set(element.attrib):
                value = element.get(attribute)
                assert re.fullmatch(r"-?[0-9]+", value) and -32768 <= int(value) <= 32767, f"{where} {attribute}"
            for attribute in ("back", "branch", "if_failed"):
                assert element.get(attribute) in (None, "true", "false"), f"{where} {attribute}"
            assert not (element.text or "").strip() and not (element.tail or "").strip(), where
            if element.tag == "bitmap":
                bitmaps[element.get("name")] = element
                for frame in element.iter("frame"):
                    assert (frame.get("png") is None) != (frame.get("map") is None), where
                    if frame.get("map"):
                        assert "\\" in frame.get("map") and int(frame.get("index")) >= 0, where
                        continue
                    assert frame.get("png") in listed, where
                    with (MENUS / frame.get("png")).open("rb") as png:
                        header = png.read(24)
                    width, height = int.from_bytes(header[16:20], "big"), int.from_bytes(header[20:24], "big")
                    logical = int(frame.get("width")), int(frame.get("height"))
                    assert width % logical[0] == 0 and width // logical[0] == height // logical[1], where
            elif element.tag == "strings":
                strings[element.get("name")] = element
            elif element.tag == "widget":
                name = element.get("name")
                assert name and name not in widgets, where
                widgets[name] = element
                assert element.get("type", "container") in ("container", "text", "spinner", "column_list"), where
                assert set(element.get("flags", "").split()) <= set(flags), where
                children = element.findall("widget") + element.findall("child")
                if element.get("type") == "spinner":
                    assert len(children) in (0, 1, 3), where
                if element.get("strings") or "items_from_strings" in element.get("list_flags", ""):
                    assert element.get("type") == "spinner" and not children, where
                if element.get("setting"):
                    assert len(element.get("strings").split("|")) == len(element.get("values").split("|")), where
                for attribute in ("bitmap", "header_bitmap", "footer_bitmap"):
                    references.append((where, bitmaps, element.get(attribute)))
                references.append((where, strings, element.get("string_list")))
                references.append((where, widgets, element.get("description")))
            elif element.tag == "child" or element.tag == "conditional":
                references.append((where, widgets, element.get("widget")))
            elif element.tag == "on":
                assert set(element.get("event").split()) <= set(events), where
                run = element.get("run")
                assert run is None or run in functions or run.startswith("unwired "), where
                assert element.get("otherwise") is None or run, where
                for attribute in ("open", "replace", "focus", "widget", "otherwise"):
                    references.append((where, widgets, element.get(attribute)))
            elif element.tag == "data":
                assert element.get("input") in inputs or element.get("input").startswith("unwired "), where
    for where, names, name in references:
        if name and "\\" not in name:
            assert name in names, f"{where} {name}"


def test_two_menu_sets():
    """Two menu sets to choose: the Chupathingy menus and the Xbox's. Gearbox's
    ("gearbox", or the older "pc") is not one now: menu_tags.c's
    menus_chosen gives the Xbox's for it, every MENU STYLE choice offers the
    two, and the game tells the player once, in the main menu's note in the
    game's own look (guide.c's _toast_menus_retired), never an OS dialog
    (tools/test_port_config.py)."""
    root = MENUS.parent.parent.parent
    tags = (root / "port/linux/game/menu_tags.c").read_text()
    chosen = tags[tags.index("static short menus_chosen(void)\n{"):]
    chosen = chosen[:chosen.index("\n}\n")]
    assert "return _menus_pc" not in chosen
    assert re.search(r'"gearbox"\) \|\| !strcmp\(lower, "pc"\)', chosen)
    rows = (root / "port/linux/src/settings_rows.c").read_text()
    assert 'menus_choices[] = { "chupathingy", "xbox", NULL };' in rows
    spinners = re.findall(r'setting="display\.menus" values="([^"]+)"',
                          "".join(path.read_text() for path in MENUS.rglob("*.xml")))
    assert spinners and all(values == "chupathingy|xbox" for values in spinners), spinners
    guide = (root / "port/common/ui/game/guide.c").read_text()
    assert '"Gearbox menus were retired.",\n\t\t\t"You\'re on the Xbox menus now. MENU STYLE is in the Guide."' in guide
    # (and the Guide's SETTINGS has MENU STYLE, which the Xbox menus' MORE SETTINGS opens on: #1210)
    assert re.search(r'\{ _in_display \| _in_guide, "MENU STYLE", "display\.menus"', rows)
    widget = (root / "source/interface/ui_widget.c").read_text()
    assert 'guide_open_setting("display.menus");' in widget and 'L"MORE SETTINGS"' in widget
    # (written as "xbox" once the note is drawn, so it comes once)
    drawn = guide[guide.index("static void render_toast(void)"):]
    assert "config_menus_retired_seen();" in drawn[:drawn.index("\n}\n")]
    platform = (root / "port/linux/src/sdl_platform.c").read_text()
    assert "menus_retired" not in platform and "Gearbox" not in platform


def test_menu_settings_exist():
    """Every setting a menu's spinner sets is one of config.toml's
    (port/linux/src/port_config.c) or of the profile (menu_functions.c), and
    the keyboard's controls are the same in the settings, in the controls'
    screen and in the input code."""
    root = MENUS.parent.parent.parent
    config = (root / "port/linux/src/port_config.c").read_text()
    functions = (root / "port/linux/game/menu_functions.c").read_text()
    known = set(re.findall(r'^\t\{ "([a-z_]+\.[a-z_]+)", _config_', config, re.M))
    profile = set(re.findall(r'\{ "(profile\.[a-z_]+)", \d', functions))
    for path in (MENUS / "ce").glob("*.xml"):
        for setting in re.findall(r'setting="([^"]+)"', path.read_text()):
            assert setting in known | profile, f"{path.name}: {setting}"
    # (DELTA's key and button: its own Settings set them, not the Controls screen; game/guide.c)
    guide = {"controls.delta", "controls.delta_button"}
    # (and the screenshot and clip keys, desktop-only and set in config.toml:
    # port/linux/src/capture.c)
    guide |= {"controls.screenshot", "controls.capture_buttons", "controls.clip"}
    # (and Forge's monitor's keys, set in config.toml: port/common/modes/forge/game/forge.c)
    guide |= {"controls.forge_" + name for name in ("up", "down", "fast", "grab", "rotate", "nearer", "farther",
                                                   "copy", "delete", "upright", "speed", "nudge", "menu", "monitor")}
    controls = set(re.findall(r'"(controls\.[a-z_]+)"', (root / "port/common/input/host/xinput_sdl.c").read_text())) - guide
    # (controls.controller_layout is the controller's, not a key's: controller_layout.c)
    assert controls == {name for name in known if name.startswith("controls.")} - {"controls.controller_layout"} - guide
    assert controls == set(re.findall(r'\{ "(controls\.[a-z_]+)", L"', functions))


def test_report_joined_games_stops_claims():
    """network.report_joined_games = false stops both what a copy sends the
    game list about a game it joined: its own report of the game
    (browser_client_report) and the claim of its players' lines in the
    host's report (browser_claim_game, /v1/claim). A game it hosts is
    claimed unless network.report_hosted_games is off."""
    root = MENUS.parent.parent.parent
    browser = (root / "port/linux/src/browser.c").read_text()
    for function in ("browser_client_report", "browser_claim_game"):
        # (browser_client_report says whether it sent: int, return 0)
        body = re.search(r"^(?:void|int) " + function + r"\(.*?^\}", browser, re.M | re.S).group(0)
        gate = re.search(r'!config_boolean\("network\.report_joined_games"\)\s*(?:\|\|\s*'
                         r'!p2p_joined_invite\(|\)\s*return 0;)', body)
        assert gate, function
        assert re.search(r"return( 0)?;", body[gate.start():]), function
    readme = (root / "port/linux/README.md").read_text()
    row = next(line for line in readme.splitlines() if line.startswith("| `network.report_joined_games`"))
    assert "/v1/claim" in row


def test_joined_invite_follows_the_joined_host():
    """Every join (a listed game, an invite, a direct address, the local
    network, a server's change of game) goes through
    network_game_client_initiate_join_game, which tells p2p the host it
    joins (p2p_joining_host); an invite of another host is forgotten, so a
    game's report never goes out under a previous game's invite. Hosting
    has no joined invite."""
    root = MENUS.parent.parent.parent
    manager = (root / "source/networking/network_client_manager.c").read_text()
    join = re.search(r"^boolean network_game_client_initiate_join_game\(.*?^\}", manager, re.M | re.S).group(0)
    assert "p2p_joining_host(network_game_client_joined_host)" in join
    p2p = (root / "port/linux/src/p2p.c").read_text()
    forget = re.search(r"^void p2p_joining_host\(.*?^\}", p2p, re.M | re.S).group(0)
    assert "p2p_identifier_from_hash(p2p.join_host_hash" in forget
    assert "memset(p2p.join_host_hash" in forget and "memset(p2p.join_token" in forget
    joined = re.search(r"^int p2p_joined_invite\(.*?^\}", p2p, re.M | re.S).group(0)
    assert "!p2p.hosting" in joined
    # (an invite whose host is reached already is still the joined one: a
    # game hosted in between forgot it, and a rejoin from the game list
    # finds the host connected)
    invite = re.search(r"^static int join_invite\(.*?^\}", p2p, re.M | re.S).group(0)
    connected = invite[invite.index("if (peer && peer->connected)"):]
    connected = connected[:connected.index("return 1;")]
    assert "memcpy(p2p.join_host_hash, hash" in connected and "memcpy(p2p.join_token, token" in connected


LEGACY_KEY_PROGRAM = r"""
#include <stdio.h>
#include <string.h>
#include "legacy_game_key_rules.h"

int main(int argc, char **argv)
{
	char text[LEGACY_GAME_KEY_PREIMAGE_SIZE];
	unsigned long address = 0;
	int part, length;

	(void)argc;
	for (part = 0; part < 4; part++)
		address = address << 8 | (unsigned long)strtoul(strtok(part ? NULL : argv[1], "."), NULL, 10);
	length = legacy_game_key_preimage(address, (unsigned short)atoi(argv[2]), text, (int)sizeof(text));
	if (!length)
		printf("none\n");
	else
		fwrite(text, 1, (size_t)length, stdout);
	return 0;
}
"""


@pytest.fixture(scope="module")
def legacy_key_binary(tmp_path_factory):
    found = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not found:
        pytest.skip("no C compiler")
    folder = tmp_path_factory.mktemp("legacy_key")
    shutil.copy(MENUS.parent.parent.parent / "port/linux/src/legacy_game_key_rules.h", folder)
    (folder / "main.c").write_text(LEGACY_KEY_PROGRAM.replace("#include <string.h>", "#include <string.h>\n#include <stdlib.h>"))
    binary = folder / "run"
    subprocess.run([found, "-std=gnu11", "-Wall", "-Werror", f"-I{folder}", "-o", str(binary), str(folder / "main.c")],
                   check=True)
    return binary


@pytest.mark.parametrize("address, port, keyed", [
    ("203.0.113.7", 2302, True), ("8.8.8.8", 2303, True), ("198.51.100.1", 2302, True),
    ("127.0.0.1", 2302, False), ("10.1.2.3", 2302, False), ("172.16.0.1", 2302, False),
    ("172.31.255.1", 2302, False), ("172.32.0.1", 2302, True), ("192.168.1.10", 2302, False),
    ("169.254.3.4", 2302, False), ("100.64.0.2", 2302, False), ("100.127.0.2", 2302, False),
    ("100.128.0.2", 2302, True), ("0.0.0.0", 2302, False), ("224.0.0.1", 2302, False),
    ("255.255.255.255", 2302, False), ("192.0.0.8", 2302, False), ("203.0.113.7", 0, False),
])
def test_legacy_game_key_internet_hosts_only(legacy_key_binary, address, port, keyed):
    """A game joined without an invite (a Legacy host's, by its address) is
    named in its players' reports by its host's internet address and port,
    hashed: never a system link, loopback or tunnel address (100.64.0.0/10:
    internet play's peers, another address on each player's machine)"""
    out = subprocess.run([str(legacy_key_binary), address, str(port)], capture_output=True, check=True).stdout
    if keyed:
        assert out == f"chupathingy legacy game v1\n{address}:{port}".encode()
    else:
        assert out == b"none\n"


def test_legacy_hosts_games_are_reported_without_an_invite():
    """A host with no Delta session (a Legacy build's) joined from the list,
    by its address or by a server's change of game has no joined invite
    (p2p_joining_host forgot any other host's): its players' reports name
    it by "game_key", the hash of where it was joined. The invite still
    comes first, a Delta host's game joined another way is not reported,
    and network.report_joined_games = false stops it all"""
    root = MENUS.parent.parent.parent
    manager = (root / "source/networking/network_client_manager.c").read_text()
    join = re.search(r"^boolean network_game_client_initiate_join_game\(.*?^\}", manager, re.M | re.S).group(0)
    assert "network_game_client_joined_address =" in join and "network_game_client_joined_port =" in join
    browser = (root / "port/linux/src/browser.c").read_text()
    report = re.search(r"^int browser_client_report\(.*?^\}", browser, re.M | re.S).group(0)
    assert report.index('config_boolean("network.report_joined_games")') < report.index("p2p_joined_invite(")
    assert report.index("p2p_joined_invite(") < report.index("joined_legacy_game_key(")
    assert '"game_key"' in report
    key = re.search(r"^static int joined_legacy_game_key\(.*?^\}", browser, re.M | re.S).group(0)
    assert key.index("delta_peer_game_on_delta()") < key.index("network_game_client_joined_host_address(")
    assert "legacy_game_key_preimage(" in key and "p2p_sha256(" in key


def test_host_hears_of_failed_joins():
    """#1518: a player's join this host answered, whose tunnel never got
    through (the punch timed out), is counted while hosting; the Guide takes
    the count (p2p_take_failed_joins) and tells the host in a toast that
    blames neither router, with the joiner's own hint. Nothing new is sent:
    the count is this machine's alone."""
    root = MENUS.parent.parent.parent
    p2p = (root / "port/linux/src/p2p.c").read_text()
    peers = re.search(r"^static void update_peers\(.*?^\}", p2p, re.M | re.S).group(0)
    timeout = peers[peers.index("elapsed(peer->offered_time, PUNCH_TIMEOUT)"):]
    timeout = timeout[:timeout.index("drop_peer(")]
    assert "!peer->is_host && p2p.hosting" in timeout and "p2p.failed_joins++" in timeout
    take = re.search(r"^int p2p_take_failed_joins\(.*?^\}", p2p, re.M | re.S).group(0)
    assert "pthread_mutex_lock(&p2p_lock)" in take and "p2p.failed_joins = 0" in take
    guide = (root / "port/common/ui/game/guide.c").read_text()
    note = re.search(r"^static void failed_joins_note\(.*?^\}", guide, re.M | re.S).group(0)
    assert "p2p_take_failed_joins()" in note and "JOIN_HINT_NO_CONNECTION" in note
    assert "JOIN_HOST_FAILED_ONE" in note and "JOIN_HOST_FAILED_SOME" in note
    update = re.search(r"^void guide_update\(.*?^\}", guide, re.M | re.S).group(0)
    assert update.index("failed_joins_note();") < update.index("toasts_next();")
    reasons = (root / "port/linux/include/halo_join_reasons.h").read_text()
    for name in ("JOIN_HOST_FAILED_ONE", "JOIN_HOST_FAILED_SOME"):
        line = re.search(r'#define ' + name + r' "([^"]*)"', reasons).group(1)
        assert "host" not in line.lower() and len(line.replace("%d", "16")) < 96



def test_movie_lets_go_of_its_flags_before_the_main_menu_loads():
    """#267: a movie that returns to the main menu (the intro) lifts the
    menus' input suppression, and lets go of its flags and frame rate
    throttle before main_menu_load, so a movie that load starts keeps its
    own flags (and the suppression it set stays its to lift)."""
    root = Path(__file__).resolve().parent.parent
    bink = (root / "source/bink/bink_playback.c").read_text()
    stop = re.search(r"^void bink_playback_stop\(.*?^\}", bink, re.M | re.S).group(0)
    assert stop.index("event_manager_suppress(FALSE);") < stop.index("main_menu_load();")
    assert stop.index("flags = bink_globals.flags;") < stop.index("bink_globals.flags = 0;")
    assert stop.index("bink_globals.flags = 0;") < stop.index("main_menu_load();")
    assert stop.index("global_frame_rate_throttle = saved_frame_rate_throttle;") < stop.index("main_menu_load();")
    assert "TEST_FLAG(flags, _bink_playback_return_to_main_menu_when_finished_bit)" in stop
    assert stop.count("bink_globals.flags = 0;") == 1

def test_report_hosted_games_keeps_listing():
    """network.report_hosted_games = false stops what a host sends the game
    list about its games (the carnage report, the Delta Stats batch and its
    own players' claims) and not the listing, and Network Setup's PRIVACY sets
    it."""
    root = MENUS.parent.parent.parent
    browser = (root / "port/linux/src/browser.c").read_text()
    for function in ("browser_report_game", "browser_claim_game"):
        body = re.search(r"^void " + function + r"\(.*?^\}", browser, re.M | re.S).group(0)
        assert 'config_boolean("network.report_hosted_games")' in body, function
    hosting = re.search(r"^static void update_hosting\(.*?^\}", browser, re.M | re.S).group(0)
    assert "report_hosted_games" not in hosting
    upload = (root / "port/linux/src/event_upload.c").read_text()
    assert 'config_boolean("network.report_hosted_games")' in upload
    privacy = (MENUS / "ce/main_menu.settings_select.player_setup.player_profile_edit.network_setup.xml").read_text()
    for setting in ("network.report_hosted_games", "network.report_events", "network.report_joined_games",
                    "crash_reports.upload"):
        assert f'setting="{setting}"' in privacy, setting
    readme = (root / "port/linux/README.md").read_text()
    assert any(line.startswith("| `network.report_hosted_games`") for line in readme.splitlines())


def c_format_json(format_text: str, values: list) -> str:
    """a C printf format of JSON members (%d, %ld, %s only) filled in"""
    parts = iter(values)
    return re.sub(r"%l?[ds]", lambda m: str(next(parts)), format_text.encode().decode("unicode_escape"))


def test_minimal_report_lines():
    """A carnage report line of a player not on Chupathingy (the host's
    report), or of anyone but the reporter (a client's report), is only the
    scoreboard's numbers: name, team, place, score, kills, deaths (and the
    host's claim tag). Its recorded parts (medals, weapons, ...) never go."""
    root = MENUS.parent.parent.parent
    report = (root / "port/linux/src/game_report.c").read_text()
    body = re.search(r"^char \*game_report_json\(.*?^\}", report, re.M | re.S).group(0)
    minimal = re.search(r"if \(player->minimal\)\s*\{.*?append\(report, size, used, \"(.*?)\",", body, re.S).group(1)
    line = json.loads('{"name": "Someone"' + c_format_json(minimal, [1, 2, 3, 4, 5]) + "}")
    assert set(line) == {"name", "team", "place", "score", "kills", "deaths"}
    # (the tag stays, so a Chupathingy player the handshake missed can still claim it)
    assert body.index("if (player->minimal)") < body.index('"tag\\"')
    assert "if (line_has_extra(player))" in body
    assert "return !player->minimal && player->extra" in report
    # (the host's report alone tags its lines: browser.c's report_json)
    browser = (root / "port/linux/src/browser.c").read_text()
    assert "tag_invite ? report_line_tag : NULL" in browser
    stats = (root / "port/linux/game/game_stats.c").read_text()
    departed = re.search(r"if \(!full\)\s*\{\s*return stats_append\(text, size, used, \"(.*?)\",", stats, re.S).group(1)
    assert set(json.loads(c_format_json(departed, ['"Someone"', 1, 2, 3]))) == {"name", "team", "kills", "deaths"}
    # (departed players in full only on the host's report, and only Chupathingy players)
    assert "host && game_stats.departed[index].delta" in stats
    full = re.search(r"^boolean game_stats_line_full\(.*?^\}", stats, re.M | re.S).group(0)
    assert "local_player_index != NONE" in full and "return host && (" in full
    engine = (root / "source/game/game_engine.c").read_text()
    assert "line->minimal = !game_stats_line_full(ranking[index].player_index, server != NULL);" in engine


def test_report_events_stops_only_events():
    """network.report_events = false stops the Delta Stats batch
    (event_upload.c) and nothing else: the host's carnage report goes
    whenever the game is listed (network.list_hosted_games), and the docs
    say so."""
    root = MENUS.parent.parent.parent
    upload = (root / "port/linux/src/event_upload.c").read_text()
    assert 'config_boolean("network.report_events")' in upload
    browser = (root / "port/linux/src/browser.c").read_text()
    assert "report_events" not in browser
    assert 'config_boolean("network.list_hosted_games")' in browser
    readme = (root / "port/linux/README.md").read_text()
    row = next(line for line in readme.splitlines() if line.startswith("| `network.report_events`"))
    assert "list_hosted_games" in row and "hardware ID" in row
    row = next(line for line in readme.splitlines() if line.startswith("| `network.list_hosted_games`"))
    assert "carnage report" in row


def test_no_hardware_id_in_events():
    """No hardware ID, nor a hash of one, goes in a Delta Stats batch."""
    root = MENUS.parent.parent.parent
    for path in ("port/linux/src/event_log.c", "port/linux/src/event_log.h", "port/linux/game/game_events.c"):
        text = (root / path).read_text()
        assert "hardware_id" not in text and not re.search(r"\bident\b|blake2b", text), path


def test_default_brokers_are_brokers_txt():
    """The brokers a game uses with no brokers.txt beside its config.toml
    (p2p_signal.c's DEFAULT_BROKERS) are port/assets/network/brokers.txt's."""
    root = MENUS.parent.parent.parent
    listed = [line.split("#", 1)[0].strip()
              for line in (root / "port/assets/network/brokers.txt").read_text().splitlines()]
    default = re.search(r'^#define DEFAULT_BROKERS "([^"]*)"',
                        (root / "port/linux/src/p2p_signal.c").read_text(), re.M).group(1)
    assert default.split(",") == [line for line in listed if line]


def test_p2p_signatures_and_listings(tmp_path):
    """internet play's Ed25519 (RFC 8032), the X25519 key of a seed, and the
    server browser's listings from host to browser (tools/p2p_lobby_check.c),
    built with the flags ninja gives the platform layer; and a broker's burst
    on subscribing, whose live games the queue's intake checks keep"""
    import shlex

    if not shutil.which("clang") or not shutil.which("ninja") or not Path("build.ninja").is_file():
        pytest.skip("needs clang, ninja and a configured build")
    command = subprocess.run(["ninja", "-t", "commands", "build/linux/obj/port/linux/src/p2p_crypto.o"],
                             capture_output=True, text=True, check=True).stdout.strip().splitlines()[-1]
    words = shlex.split(command)
    # (the compiler, and whatever runs it, ccache in CI: up to the first flag)
    while words and not words[0].startswith("-"):
        words = words[1:]
    flags = []
    skip = False
    for word in words:
        if skip:
            skip = False
        elif word in ("-MF", "-o", "-c"):
            skip = True
        elif word == "-MMD" or word.startswith("-flto") or word.startswith("-fprofile-use"):
            continue
        else:
            flags.append(word)

    def build(name, *defines):
        program = tmp_path / name
        built = subprocess.run(["clang", *flags, *defines, "-O1", "-no-pie", "-Wl,--unresolved-symbols=ignore-all",
                                "-o", str(program), "tools/p2p_lobby_check.c", "port/linux/src/p2p_crypto.c", "port/common/content/game/content_sha256.c",
                                "port/linux/src/p2p_lobby.c", "port/linux/src/p2p_copies.c",
                                "port/linux/src/delta_compat.c",
                                "port/third_party/monocypher/monocypher.c",
                                "port/third_party/monocypher/monocypher-ed25519.c"],
                               capture_output=True, text=True)
        assert built.returncode == 0, built.stderr[-4000:]
        return program

    result = subprocess.run([str(build("p2p_lobby_check"))], capture_output=True, text=True, timeout=60)
    assert result.returncode == 0, result.stdout
    assert "PASS" in result.stdout
    # a broker's burst on subscribing, with the queue's intake reading a
    # listing's time alone (1) or its version alone (2): live games lost
    for checks in (1, 2):
        program = build(f"p2p_lobby_check_{checks}", f"-DP2P_LOBBY_INTAKE_CHECKS={checks}")
        result = subprocess.run([str(program), "burst"], capture_output=True, text=True, timeout=60)
        assert result.returncode == 1 and "BURST FAIL" in result.stdout, (checks, result.stdout)


# ---------- system link's stand-in machines (tools/system_link_bots.py)


def test_system_link_bots_messages_are_the_games():
    """the stand-in machines number their messages as network_messages.h does,
    and send each at the size network_messages.c's fields decode (pad 0,
    bytes 1, shorts 2, longs 4; an array a count byte and one element)"""
    import struct
    import time
    import types
    from tools import system_link_bots as bots

    root = Path(__file__).resolve().parents[1]
    header = (root / "source/networking/network_messages.h").read_text()
    enum = header[header.index("enum network_game_message_type"):]
    names = re.findall(r"\t_message_(\w+)", enum[:enum.index("};")])
    for name, value in vars(bots).items():
        if name.lower() in names:
            assert names.index(name.lower()) == value, name
    sizes = {}
    source = (root / "source/networking/network_messages.c").read_text()
    for fields, name in re.findall(r"\t\{\n((?:\t\t.*\n)*?)\t\},\n\tNETWORK_GAME_MESSAGE_DEFINITION\((\w+),", source):
        sizes[name] = sum(int(count) * {"pad": 0, "bytes": 1, "shorts": 2, "longs": 4}.get(kind, 0) + (kind == "array")
                          for kind, count in re.findall(r"_data_packet_field_(\w+), (\d+)", fields))

    sent = []
    machine = bots.Machine(1, "127.0.0.2", "127.0.0.1", print)
    machine.udp.close()
    machine.send = sent.append
    machine.udp = types.SimpleNamespace(sendto=lambda data, address: sent.append(data))
    machine.joined()
    machine.handle(bots.SERVER_MACHINE_ACCEPTED, struct.pack(">ih", 0, 1))
    settings = bytes(0x24) + b"levels\\test\\bloodgulch\\bloodgulch".ljust(0x80, b"\0")
    machine.handle(bots.SERVER_GAME_SETTINGS_UPDATE, struct.pack(">HHH", len(settings), 0, len(settings)) + settings)
    machine.tick(time.monotonic())
    machine.handle(bots.SERVER_BEGIN_GAME, b"")
    machine.tick(time.monotonic() + 60)
    machine.handle(bots.SERVER_GAME_UPDATE, struct.pack(">I", 1))
    machine.tick(time.monotonic())
    assert len(sent) == 6
    for data in sent:
        name = names[data[-1]]
        assert len(data) - 4 == sizes[name], name


# ---------- the wire format (tools/network_format.py)


def test_network_format_is_the_recorded_one():
    """what the machines send each other is what port/linux/network_format.txt
    records for HALO_PORT_NETWORK_VERSION, and NETCODE.md says what that
    version changed."""
    from tools import network_format

    problems = network_format.check()
    assert not problems, "\n".join(problems)


# ---------- the tag validator (port/common/content/game/tag_validate.c)

RETAIL_MAPS = Path("assets/maps")
MAP_VALIDATE = Path("build/linux/map_validate")


def _retail_maps():
    maps = sorted(RETAIL_MAPS.glob("*.map"))
    if not maps or not MAP_VALIDATE.is_file():
        pytest.skip("needs the retail maps in assets/maps and ninja linux's build/linux/map_validate")
    return maps


def test_retail_maps_need_no_corrections():
    """every retail map in assets/maps passes the tag validator, each of its
    structure bsps too, with no correction: the schemas (tag_schema_*.c)
    say what the game's own maps hold"""
    maps = _retail_maps()
    result = subprocess.run([str(MAP_VALIDATE), "--strict", *map(str, maps)], capture_output=True, text=True,
                            timeout=1800)
    assert result.returncode == 0, result.stdout[-6000:]


def test_tag_validator_survives_damaged_maps():
    """retail maps with a few of their tags' words changed at random: the
    validator never crashes or hangs, and a map it lets through is clean
    when checked again"""
    maps = _retail_maps()
    chosen = [path for path in maps if path.stem in ("bloodgulch", "a10", "ui")] or maps[:1]
    result = subprocess.run([str(MAP_VALIDATE), "--fuzz", "300", "--seed", "1", *map(str, chosen)],
                            capture_output=True, text=True, timeout=1800)
    assert result.returncode == 0, (result.stdout + result.stderr)[-6000:]


def test_menus_quit_on_android():
    """The menus' Quit quits on Android too (it did nothing there): Android's
    build has no SDL_PushEvent, so platform_request_quit marks it and the
    next platform_pump_events exits."""
    root = MENUS.parent.parent.parent
    platform = (root / "port/linux/src/sdl_platform.c").read_text()
    request = re.search(r"^void platform_request_quit\(.*?^\}", platform, re.M | re.S).group(0)
    assert re.search(r"#ifdef HALO_ANDROID\s*android_quit_requested = TRUE;\s*#else", request)
    pump = re.search(r"^void platform_pump_events\(.*?^\}", platform, re.M | re.S).group(0)
    # (Android's quit's exit: PLATFORM_EXIT_SUCCESS, tools/test_android_quit_exit.py)
    assert re.search(r"if \(android_quit_requested\)\s*\{[^}]*PLATFORM_EXIT_SUCCESS\(\);", pump)
    assert "SDL_PushEvent" not in (root / "port/android/host_imports.list").read_text()


def test_guide_test_steps_are_for_debug_builds_only():
    """debug.delta_test presses DELTA's buttons (accepting an invite,
    kicking from a clan): a release build (HALO_RELEASE) compiles that out
    and keeps the setting harmless"""
    guide = (Path(__file__).resolve().parent.parent / "port/common/ui/game/guide.c").read_text()
    gated = re.search(r"#ifdef HALO_RELEASE\nstatic void debug_steps\(void\)\n\{\n\}\n#else\n(.*?)\n#endif\n", guide, re.S)
    assert gated, "debug_steps has no empty release version"
    assert 'config_string("debug.delta_test")' in gated.group(1)
    assert guide.count('"debug.delta_test"') == 1
