"""Runs the C tests of our client's side of Halo Custom Edition 1.0.10's
connection (port/linux/src/ce_client.c, with the shared wire in
ce_wire.c), its join (ce_join.c, ce_reader.c, ce_deltas.c,
ce_map_checksum.c), its player's updates (ce_input.c) and corrections
(ce_correction.c) against our dedicated server's side of the same wire
(port/common/server/host/ce_transport.c, ce_messages.c), in one process on a
made-up clock with packets lost on the way (port/linux/tests/
ce_client_test.c, ce_join_test.c, ce_input_test.c,
ce_correction_test.c, the game settings' clean-up in ce_settings_test.c, and the object and
player deltas as read in ce_objects_read_test.c, players' creation,
spawns and places among them, and the server's word on the game in
ce_game_state_test.c); and the payload reader against its oracle
(tools/ce_delta_oracle.py). Nothing goes on a network.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
"""
import shutil
import subprocess
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent

SRC = ROOT / "port" / "linux" / "src"
SHARED = [SRC / "ce_client.c", SRC / "ce_wire.c", ROOT / "port" / "common" / "server" / "host" / "ce_transport.c",
          ROOT / "port" / "common" / "server" / "host" / "ce_messages.c"]
TESTS = {
    "ce_client_test": [ROOT / "port" / "linux" / "tests" / "ce_client_test.c"],
    "ce_join_test": [ROOT / "port" / "linux" / "tests" / "ce_join_test.c", SRC / "ce_join.c", SRC / "ce_reader.c", SRC / "ce_deltas.c",
                     ROOT / "port" / "common" / "content" / "host" / "ce_map_checksum.c"],
    "ce_input_test": [ROOT / "port" / "linux" / "tests" / "ce_input_test.c", SRC / "ce_input.c", SRC / "ce_reader.c",
                      SRC / "ce_deltas.c"],
    "ce_settings_test": [ROOT / "port" / "linux" / "tests" / "ce_settings_test.c", SRC / "ce_settings.c"],
    "ce_objects_read_test": [ROOT / "port" / "linux" / "tests" / "ce_objects_read_test.c", SRC / "ce_objects_read.c",
                             SRC / "ce_reader.c", SRC / "ce_deltas.c"],
    "ce_game_state_test": [ROOT / "port" / "linux" / "tests" / "ce_game_state_test.c", SRC / "ce_game_state.c",
                           SRC / "ce_reader.c", SRC / "ce_deltas.c"],
    "ce_correction_test": [ROOT / "port" / "linux" / "tests" / "ce_correction_test.c", SRC / "ce_correction.c",
                           SRC / "ce_input.c", SRC / "ce_reader.c", SRC / "ce_deltas.c"],
}


@pytest.mark.parametrize("name", sorted(TESTS))
def test_ce_client(name, tmp_path):
    """Builds the client's side and the server's together, warnings as
    errors (with the address and undefined behavior sanitizers where the
    compiler has them), and runs the tests."""
    if sys.platform == "win32":
        pytest.skip("the server's side is built with POSIX threads and sockets' headers")
    cc = next((path for path in map(shutil.which, ("clang", "cc", "gcc")) if path), None)
    if not cc:
        pytest.skip("no C compiler")
    binary = tmp_path / name
    sources = TESTS[name] + SHARED
    flags = ["-std=gnu11", "-Wall", "-Wextra", "-Werror", "-O1", "-g"]
    libraries = ["-lpthread", "-lm"]
    build = subprocess.run([cc, *flags, "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                            *map(str, sources), *libraries, "-o", str(binary)], capture_output=True, text=True)
    if build.returncode != 0:
        build = subprocess.run([cc, *flags, *map(str, sources), *libraries, "-o", str(binary)],
                               capture_output=True, text=True)
    assert build.returncode == 0, build.stdout + build.stderr
    result = subprocess.run([str(binary)], capture_output=True, text=True, timeout=120)
    assert result.returncode == 0 and "ok" in result.stdout, result.stdout + result.stderr


def test_reader_matches_oracle(tmp_path):
    """The C reader (port/linux/tests/ce_reader_dump.c) and the oracle
    (tools/ce_delta_oracle.py, written on its own) read the same random
    payloads, whole and partial deltas of every kind, the compact motion,
    payloads cut short or breaking a rule, into the same lines."""
    cc = next((path for path in map(shutil.which, ("clang", "cc", "gcc")) if path), None)
    if not cc:
        pytest.skip("no C compiler")
    sys.path.insert(0, str(ROOT))
    from tools import ce_delta_oracle

    binary = tmp_path / "ce_reader_dump"
    sources = [ROOT / "port" / "linux" / "tests" / "ce_reader_dump.c", SRC / "ce_reader.c", SRC / "ce_deltas.c",
               SRC / "ce_wire.c"]
    flags = ["-std=gnu11", "-Wall", "-Wextra", "-Werror", "-O1", "-g"]
    build = subprocess.run([cc, *flags, "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                            *map(str, sources), "-lm", "-o", str(binary)], capture_output=True, text=True)
    if build.returncode != 0:
        build = subprocess.run([cc, *flags, *map(str, sources), "-lm", "-o", str(binary)], capture_output=True,
                               text=True)
    assert build.returncode == 0, build.stdout + build.stderr
    rng = ce_delta_oracle.random.Random(2327)
    payloads = [(index & 1, ce_delta_oracle.random_payload(rng, index & 1, broken=index % 3 == 0))
                for index in range(3000)]
    differences = ce_delta_oracle.compare(binary, payloads)
    assert not differences, differences[:3]
    # (and the oracle's own payloads, whole ones, read to their end)
    assert all(ce_delta_oracle.read_payload(payload, compact)[-1].startswith("end")
               for index, (compact, payload) in enumerate(payloads) if index % 3)
