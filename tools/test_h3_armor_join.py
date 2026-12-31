"""The host's armor check of Halo 3 joiners: a joiner's Halo 3 grant (CGRT),
told to the host with its issuer's certificate on kind 58's direction 2
(port/linux/game/halo2/h2_nameplate.c), opens on the host the pieces it
grants only when it checks against the root keys and the player's card
(identity_check_account_grant). port/linux/tests/h3_armor_join_test.c
builds h3_armor.c and identity.c as they are, over a fake card table, with
keys of its own, never the network's. Also checks the message's layout and
its registry line.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
"""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
LINUX = ROOT / "port" / "linux"
HALO2 = LINUX / "game" / "halo2"
MONOCYPHER = ROOT / "port" / "third_party" / "monocypher"

# (h3_armor.c's few engine types, in the place of the game's cseries.h)
CSERIES = """#ifndef TEST_CSERIES_H
#define TEST_CSERIES_H
typedef int boolean;
typedef unsigned char byte;
typedef unsigned short word;
#define TRUE 1
#define FALSE 0
#define NONE -1
#endif
"""


def test_h3_armor_join(tmp_path):
    """a granted Hayabusa kept, no grant or one that doesn't check is base"""
    cc = next((path for path in map(shutil.which, ("clang", "cc", "gcc")) if path), None)
    if not cc:
        pytest.skip("no C compiler")
    include = tmp_path / "include"
    include.mkdir()
    (include / "cseries.h").write_text(CSERIES)
    # (the port's own include folder wraps stdio.h for the game: only its headers this needs, beside the test)
    for name in ("halo_console_features.h", "titles.h", "delta.h"):
        shutil.copy(LINUX / "include" / name, include)
    binary = tmp_path / "h3_armor_join_test"
    build = subprocess.run(
        [cc, "-std=c99", "-Wall", "-Werror", "-Wno-unused-function", "-O1", "-I", str(include), "-I", str(HALO2),
         "-I", str(LINUX / "src"), "-I", str(LINUX / "game"), "-I", str(MONOCYPHER),
         str(LINUX / "tests" / "h3_armor_join_test.c"), str(HALO2 / "h3_armor.c"), str(LINUX / "src" / "identity.c"),
         str(MONOCYPHER / "monocypher.c"), str(MONOCYPHER / "monocypher-ed25519.c"),
         str(ROOT / "port" / "common" / "content" / "game" / "content_sha256.c"), "-o", str(binary)],
        capture_output=True, text=True,
    )
    assert build.returncode == 0, build.stdout + build.stderr
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout + result.stderr
    assert result.stdout.strip() == "ok"


def test_message_and_registry():
    """direction 2's record: version, 2, the local player, title 3, the CGRT (112), the CISS (112)"""
    text = (HALO2 / "h2_nameplate.c").read_text(encoding="utf-8")
    record = re.search(r"struct h3_grant_message\s*\{(.*?)\};", text, re.S).group(1)
    fields = re.findall(r"\b(?:byte|struct distributed_message_header)\s+(\w+)", record)
    assert fields == ["header", "version", "direction", "controller", "title", "grant", "issuer"]
    assert "IDENTITY_GRANT_SIZE" in record and "IDENTITY_ISSUER_SIZE" in record
    assert "message.direction = 2;" in text and "h3_armor_grant_told(" in text
    registry = (ROOT / "docs" / "delta" / "registry.md").read_text(encoding="utf-8")
    line = next(row for row in registry.splitlines() if row.startswith("| 2 |") and "CGRT" in row)
    assert "not sent yet" not in line


def test_text_is_public_safe():
    for path in (LINUX / "tests" / "h3_armor_join_test.c", HALO2 / "h3_armor.c", HALO2 / "h2_nameplate.c"):
        text = path.read_text(encoding="utf-8")
        for word in ("/Volumes", "NVMe", "puma", "owner", "Claude"):
            assert word not in text, (path.name, word)
