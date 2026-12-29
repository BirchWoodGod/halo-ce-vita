"""Halo 2's network co-op goes back to the last checkpoint when everyone is
dead, on every machine.

The host reverts (main.c: the game lost) and says so (network_coop_reverted).
On a wire without checkpoint epochs nothing tells the objects, so in Halo 2
mode the host sends each machine all of its objects again and a client asks
for them again (network_objects_h2_reverted). A unit that died since the
checkpoint is a body on the client and alive on the host, at the same index:
the client makes it again rather than keep the body
(network_rules_client_keeps_object), or its players would stay dead there.

The rule is compiled from network_rules.c; the callers are read for where
they ask it. A Halo 1 game never asks (revives is Halo 2 mode's)."""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
OBJECTS = (ROOT / "port/linux/game/network_objects.c").read_text(encoding="utf-8")
COOP = (ROOT / "port/linux/game/network_coop.c").read_text(encoding="utf-8")
MAIN = (ROOT / "source/main/main.c").read_text(encoding="utf-8")

RULES = r"""
#include <stdio.h>
#include <stdlib.h>
#include "port/linux/game/network_rules.h"
#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
int main(void)
{
	int unit, dead_here, dead_on_host;

	/* a body here, alive on the host: made again */
	CHECK(!network_rules_client_keeps_object(1, 1, 1, 0));
	/* alive on both, dead on both, or dead on the host alone (killed by the change): kept */
	CHECK(network_rules_client_keeps_object(1, 1, 0, 0));
	CHECK(network_rules_client_keeps_object(1, 1, 1, 1));
	CHECK(network_rules_client_keeps_object(1, 1, 0, 1));
	/* not a unit: kept */
	CHECK(network_rules_client_keeps_object(1, 0, 1, 0));
	/* a Halo 1 game: always kept */
	for (unit = 0; unit < 2; unit++)
		for (dead_here = 0; dead_here < 2; dead_here++)
			for (dead_on_host = 0; dead_on_host < 2; dead_on_host++)
				CHECK(network_rules_client_keeps_object(0, unit, dead_here, dead_on_host));
	return 0;
}
"""


def test_the_rule(tmp_path):
    compiler = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not compiler:
        pytest.skip("no C compiler")
    source = tmp_path / "revert.c"
    source.write_text(RULES)
    binary = tmp_path / "revert"
    subprocess.run([compiler, "-std=c11", "-Wall", "-Werror", "-I", str(ROOT), str(source),
                    str(ROOT / "port/linux/game/network_rules.c"), "-o", str(binary)], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout


def test_a_client_asks_the_rule_before_it_keeps_its_object():
    start = OBJECTS.index("static void distributed_client_create(")
    body = OBJECTS[start:OBJECTS.index("\n}\n", start)]
    ask = body.index("HALO2(&& network_rules_client_keeps_object(halo2_mode_active(),")
    assert ask < body.index("objects_client_has[absolute_index] = existing_index;")
    assert body.index("distributed_client_delete(existing_index);") > ask


def test_both_sides_tell_the_objects_of_a_revert_in_halo_2_mode_alone():
    call = "HALO2(if (halo2_mode_active()) { void network_objects_h2_reverted(void); network_objects_h2_reverted(); })"
    host = COOP[COOP.index("void network_coop_reverted("):]
    host = host[:host.index("\n}\n")]
    assert call in host
    client = COOP[COOP.index("\tcase _coop_event_reverted:"):]
    client = client[:client.index("break;")]
    assert call in client
    start = OBJECTS.index("void network_objects_h2_reverted(")
    body = OBJECTS[start:OBJECTS.index("\n})\n", start)]
    assert "objects_host_machines[machine_index].time = NONE;" in body
    assert "objects_client_synchronized = FALSE;" in body and "objects_client_ask_again = TRUE;" in body


def test_the_host_reverts_when_everyone_is_dead_in_halo_2_mode_alone():
    start = MAIN.index("static void main_lost_map_private(")
    body = MAIN[start:MAIN.index("\n}\n", start)]
    hook = body.index("HALO2(else if (halo2_mode_active() && main_coop_host()) { if (main_coop_host_revert())")
    # Halo 1's rule stays as it was, after the hook
    assert body.index("else if (players_are_all_dead() || !main_coop_host_revert())") > hook
