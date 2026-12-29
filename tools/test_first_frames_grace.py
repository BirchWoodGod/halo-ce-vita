"""A host gives a machine that has just loaded its level a minute before it
drops it for silence, in every mode: its first frames make the map's
pipelines, which can take a slow GPU, a software renderer or a copy with no
pipeline cache longer than the 15-second timeout. That grace was Shadowrun,
Halo 2 and Halo 3 modes' only.

Until its first frames are over (the host has heard it steadily for a
while since it loaded), and for at most ten minutes, a machine may be
silent up to three minutes at once: a Halo 3 level's first frame on a
software renderer made its shaders for 94 s in one go, with nothing sent
(#4310).

The rule is compiled from network_rules.c; the host is read for where it
asks the rule."""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SERVER = (ROOT / "source/networking/network_server_manager.c").read_text(encoding="utf-8")

RULES = r"""
#include <stdio.h>
#include <stdlib.h>
#include "port/linux/game/network_rules.h"
#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
int main(void)
{
	/* (the host's numbers: 15 s, a minute's grace) */
	uint32_t timeout = 15000, grace = 60000;

	/* in the first frames: 20 s silent (a first frame that built every
	pipeline) is kept, past a minute is not */
	CHECK(!network_rules_loaded_machine_timed_out(20000, 20000, timeout, grace));
	CHECK(!network_rules_loaded_machine_timed_out(59000, 59000, timeout, grace));
	CHECK(network_rules_loaded_machine_timed_out(60001, 30000, timeout, grace));
	/* after the grace: the timeout as ever */
	CHECK(!network_rules_loaded_machine_timed_out(15000, 90000, timeout, grace));
	CHECK(network_rules_loaded_machine_timed_out(15001, 90000, timeout, grace));
	CHECK(network_rules_loaded_machine_timed_out(20000, 60000, timeout, grace));
	/* a grace no longer than the timeout changes nothing */
	CHECK(network_rules_loaded_machine_timed_out(15001, 0, timeout, 10000));

	/* first frames: three minutes at once, for at most ten after it loaded */
	uint32_t limit = 180000, window = 600000;

	CHECK(!network_rules_first_frames_timed_out(94000, 94000, 0, timeout, grace, limit, window));
	CHECK(!network_rules_first_frames_timed_out(77000, 172000, 0, timeout, grace, limit, window));
	CHECK(!network_rules_first_frames_timed_out(180000, 200000, 0, timeout, grace, limit, window));
	CHECK(network_rules_first_frames_timed_out(180001, 200000, 0, timeout, grace, limit, window));
	/* past the window: the rule above */
	CHECK(network_rules_first_frames_timed_out(15001, 600000, 0, timeout, grace, limit, window));
	/* over (heard steadily): the rule above, its minute's grace included */
	CHECK(!network_rules_first_frames_timed_out(59000, 30000, 1, timeout, grace, limit, window));
	CHECK(network_rules_first_frames_timed_out(60001, 30000, 1, timeout, grace, limit, window));
	CHECK(network_rules_first_frames_timed_out(15001, 90000, 1, timeout, grace, limit, window));
	CHECK(!network_rules_first_frames_timed_out(15000, 90000, 1, timeout, grace, limit, window));
	/* a limit no longer than the grace changes nothing */
	CHECK(network_rules_first_frames_timed_out(60001, 30000, 0, timeout, grace, grace, window));
	return 0;
}
"""


def test_the_rule(tmp_path):
    compiler = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not compiler:
        pytest.skip("no C compiler")
    source = tmp_path / "grace.c"
    source.write_text(RULES)
    binary = tmp_path / "grace"
    subprocess.run([compiler, "-std=c11", "-Wall", "-Werror", "-I", str(ROOT), str(source),
                    str(ROOT / "port/linux/game/network_rules.c"), "-o", str(binary)], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout


def test_the_host_asks_the_rule_in_every_mode():
    start = SERVER.index("static boolean network_game_server_client_machine_timed_out(")
    body = SERVER[start:SERVER.index("\n}\n", start)]
    loaded = body[body.index("_network_client_machine_level_loaded_bit"):]
    loaded = loaded[:loaded.index("\n\t}\n")]
    assert "network_rules_first_frames_timed_out(silence," in loaded
    assert "NETWORK_GAME_SERVER_FIRST_FRAMES_GRACE" in loaded
    assert "NETWORK_GAME_SERVER_FIRST_FRAMES_LIMIT" in loaded
    assert "network_game_server_client_machine_first_frames_over[machine->machine_index]" in loaded
    for mode in ("shadowrun_mode_active", "halo2_mode_active"):
        assert mode not in loaded, mode


def test_both_loads_start_the_grace():
    # (a machine loaded in the pregame, and one that joined the game in progress)
    assert SERVER.count("network_game_server_client_machine_loaded_times[machine->machine_index] = system_milliseconds();") == 2


def test_both_loads_start_the_first_frames():
    assert SERVER.count("\tnetwork_game_server_client_machine_first_frames_begin(machine);") == 2


def test_heard_steadily_ends_the_first_frames():
    start = SERVER.index("void network_game_server_client_machine_heard(")
    body = SERVER[start:SERVER.index("\n}\n", start)]
    assert "NETWORK_GAME_SERVER_FIRST_FRAMES_GAP" in body
    assert "NETWORK_GAME_SERVER_FIRST_FRAMES_STEADY" in body
    assert "first_frames_over[index] = TRUE" in body
    # (the time it was last heard moves after the gap is measured)
    assert body.index("FIRST_FRAMES_GAP") < body.index("machine->last_heard_time = now;")
