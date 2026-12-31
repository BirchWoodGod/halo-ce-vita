"""Players always show who they are in a game (#4768): a copy signed in to a
Delta profile proves its players (the verified name, the Halo 2 plate, the
Halo 3 armor grant: everything that goes through local_certificate in
port/linux/src/delta_peer_game.c) and sends its player ID (local_profile,
for the public card's badges) whatever SHARE MY PROFILE says. SHARE MY
PROFILE is the site's public service record (hide_stats), in both privacy
menus, and network.share_profile is retired.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
"""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LINUX = ROOT / "port" / "linux"


def read(path: Path) -> str:
    return path.read_text(encoding="latin-1")


def function_body(text: str, name: str) -> str:
    found = re.search(rf"\nstatic int {name}\([^)]*\)\s*\{{(.*?)\n\}}", text, re.S)
    assert found, f"{name} not found"
    return found.group(1)


def test_proofs_do_not_ask_share_profile():
    peer = read(LINUX / "src" / "delta_peer_game.c")
    certificate = function_body(peer, "local_certificate")
    profile = function_body(peer, "local_profile")
    for name, body in (("local_certificate", certificate), ("local_profile", profile)):
        assert "share_profile" not in body, name
    # (still only a copy that can prove: a certificate, not a server)
    assert "browser_identity_card(" in certificate and "browser_headless()" in certificate
    # (the ID only once signed in: a copy that never signed in sends none)
    assert "browser_profile_linked(" in profile and "browser_headless()" in profile


def test_nothing_reads_share_profile():
    for folder in (LINUX / "src", LINUX / "game", ROOT / "source"):
        for path in folder.rglob("*.[ch]"):
            text = read(path)
            for call in re.findall(r"config_\w+\(\s*\"network\.share_profile\"", text):
                raise AssertionError(f"{path.relative_to(ROOT)}: {call}")
    rows = read(LINUX / "src" / "settings_rows.c")
    assert '"network.share_profile"' not in rows


def test_share_profile_retired():
    config = read(LINUX / "src" / "port_config.c")
    assert re.search(r'\{\s*"network\.share_profile",\s*NULL,\s*NULL,\s*0\s*\}', config)
    assert not re.search(r'\{\s*"network\.share_profile",\s*_config_boolean', config)


def test_share_my_profile_is_the_sites():
    screen = read(LINUX / "game" / "profile_screen.c")
    row = re.search(r'\{\s*"SHARE MY PROFILE",\s*(\w+),\s*"(\w+)",\s*\{([^}]*)\},\s*\{([^}]*)\}', screen)
    assert row, "the overlay's row"
    assert row.group(1) == "_privacy_site" and row.group(2) == "hide_stats"
    values = re.findall(r'"(\w+)"', row.group(3))
    shown = re.findall(r'"(\w+)"', row.group(4))
    # (ON, the site's default, first: a public record)
    assert dict(zip(shown, values)) == {"ON": "false", "OFF": "true"} and shown[0] == "ON"
    assert "HIDE MY RECORD" not in screen
    settings = (ROOT / "tools" / "port_settings.py").read_text(encoding="utf-8")
    assert re.search(r'\("SHARE MY PROFILE:", "site\.hide_stats", \[\("ON", "false"\), \("OFF", "true"\)\]', settings)
    assert "HIDE MY RECORD" not in settings
    pages = read(ROOT / "port" / "assets" / "menus" / "chupathingy" / "settings_pages.xml")
    assert 'setting="network.share_profile"' not in pages and "HIDE MY RECORD" not in pages
