"""A host answers a client's "ready" (loaded: the host's objects, please) by
sending it the game's state again: the boundary, the objects, the aiming
and shield settings. A client sends one when it has loaded and again no
sooner than a second later while it waits; the host took as many as were
sent. It now takes four in a burst and one more each second per machine
(network_rules.h: network_rules_ready_budget_take), and drops the rest
before anything is sent for them. A dropped one costs nothing: a client
that still needs the objects asks again by itself.

The rule is compiled from network_rules.c; the handler is read for where it
asks the rule."""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
DISTRIBUTED = (ROOT / "port/linux/game/network_distributed.c").read_text(encoding="utf-8")
OBJECTS = (ROOT / "port/linux/game/network_objects.c").read_text(encoding="utf-8")

RULES = r"""
#include <stdio.h>
#include <stdlib.h>
#include "port/linux/game/network_rules.h"
#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
int main(void)
{
	struct network_rules_lobby_budget budget;
	uint32_t now = 0xFFFFF000u; /* (the clock wraps during the test) */
	int taken = 0;
	int index;

	/* the burst, then none */
	network_rules_lobby_budget_reset(&budget);
	for (index = 0; index < NETWORK_RULES_READY_BURST; index++)
		CHECK(network_rules_ready_budget_take(&budget, now));
	CHECK(!network_rules_ready_budget_take(&budget, now));
	CHECK(!network_rules_ready_budget_take(&budget, now + 500));
	/* one more each second */
	now += 1500;
	CHECK(network_rules_ready_budget_take(&budget, now));
	CHECK(!network_rules_ready_budget_take(&budget, now));
	/* a client as the game is: one a second, for a minute, across the wrap */
	network_rules_lobby_budget_reset(&budget);
	for (index = 0; index < 60; index++, now += 1000)
		CHECK(network_rules_ready_budget_take(&budget, now));
	/* a thousand a second for ten seconds: the burst, and one a second */
	network_rules_lobby_budget_reset(&budget);
	for (index = 0; index < 10000; index++, now++)
		taken += network_rules_ready_budget_take(&budget, now);
	CHECK(taken >= NETWORK_RULES_READY_BURST + 9 && taken <= NETWORK_RULES_READY_BURST + 10);
	/* a clock that goes back gives nothing */
	CHECK(!network_rules_ready_budget_take(&budget, now - 5000));
	/* a long silence: the burst again, no more */
	now += 3600000u;
	for (index = 0; index < NETWORK_RULES_READY_BURST; index++)
		CHECK(network_rules_ready_budget_take(&budget, now));
	CHECK(!network_rules_ready_budget_take(&budget, now));
	return 0;
}
"""


def test_the_rule(tmp_path):
    compiler = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not compiler:
        pytest.skip("no C compiler")
    source = tmp_path / "ready.c"
    source.write_text(RULES)
    binary = tmp_path / "ready"
    subprocess.run([compiler, "-std=c11", "-Wall", "-Werror", "-I", str(ROOT), str(source),
                    str(ROOT / "port/linux/game/network_rules.c"), "-o", str(binary)], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout


def test_the_host_asks_the_rule_before_it_sends_anything():
    start = DISTRIBUTED.index("\tcase _distributed_message_client_ready:\n\t{\n\t\tboolean loaded;")
    handler = DISTRIBUTED[start:DISTRIBUTED.index("\tcase _distributed_message_damage_events:", start)]
    take = handler.index("network_rules_ready_budget_take(&distributed_ready_budgets[machine_index]")
    assert handler.index("break;", take) < handler.index("distributed_machine_loaded(machine_index)")
    for sent in ("distributed_send_boundary(", "network_objects_client_asked(", "distributed_tell_aim_assist(",
                 "distributed_send_all_statistics(", "distributed_send_game_state("):
        assert take < handler.index(sent), sent


def test_a_machine_that_joins_starts_with_a_full_budget():
    start = DISTRIBUTED.index("void network_distributed_machine_gone(")
    body = DISTRIBUTED[start:DISTRIBUTED.index("\n}\n", start)]
    assert "network_rules_lobby_budget_reset(&distributed_ready_budgets[machine_index]);" in body


def test_a_client_never_asks_faster_than_the_budget_refills():
    # (the client's own pace: a second or more between asks)
    assert "CLIENT_READY_INTERVAL_TICKS = TICKS_PER_SECOND," in OBJECTS
    assert "CLIENT_RETRY_TICKS = HOST_OBJECTS_RESEND_TICKS + TICKS_PER_SECOND," in OBJECTS
