"""With internet play off (network.online false) the Workshop asks Steam for
nothing: not its browse page, an item's details, a creator's profile or a
picture (port/linux/src/workshop_browser.c). The list shows what is
installed.

Every request the Workshop makes goes through two functions of its own,
which look at the setting before they ask. This reads the code: nothing else
in the file reaches the HTTP functions."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
WORKSHOP = (ROOT / "port/linux/src/workshop_browser.c").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^(?:static )?[a-zA-Z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


def calls(name):
    return [match.start() for match in re.finditer(r"(?<![a-z_])" + name + r"\(", WORKSHOP)]


def test_the_setting_or_this_computer():
    asked = function(WORKSHOP, "steam_asked")
    assert 'return config_boolean("network.online") || http_url_on_this_computer(url);' in asked


def test_a_request_looks_first():
    request = function(WORKSHOP, "steam_request_as")
    gate = request.index("if (!steam_asked(url))")
    assert gate < request.index("return 0;") < request.index("posix_browser_request_as(")
    assert request.count("posix_browser_request_as(") == 1


def test_a_download_looks_first():
    download = function(WORKSHOP, "steam_download_open")
    gate = download.index("if (!steam_asked(url))")
    assert gate < download.index("return 0;") < download.index("posix_browser_download_open(")
    assert download.count("posix_browser_download_open(") == 1


def test_nothing_else_asks():
    # (each HTTP function is called once, inside its gate)
    assert len(calls("posix_browser_request_as")) == 1
    assert len(calls("posix_browser_download_open")) == 1
    for name in ("posix_browser_request", "posix_browser_send"):
        assert not calls(name), name
    # (and the Workshop's requests all go through the gates: seven and one,
    # besides the definitions)
    assert len(calls("steam_request_as")) == 8
    assert len(calls("steam_download_open")) == 2

