"""Halo 2 and Halo 3 modes' build stamp (port/linux/game/halo2/h2_net_stamp.c):
a host of those modes tells each machine that has loaded its stamp, one
number for what the level builders make and for the modes' message layouts,
and a joiner whose stamp is another leaves the game and says why. Additive: a
build before it drops the message, a Halo 1 game never carries it, and a
host before it sends none: its joiner leaves once the game has gone a while
without one, and says why.

These read the source. HALO_H2_BUILD_STAMP_TEST=<number> on one client of
tools/h2_loopback_match.py shows the refusal with one build."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
GAME = ROOT / "port" / "linux" / "game"
STAMP = GAME / "halo2" / "h2_net_stamp.c"
DISTRIBUTED = GAME / "network_distributed.c"


def read(path):
    return path.read_text(encoding="utf-8", errors="replace")


def function(text, start):
    body = text[text.index(start):]
    return body[:body.index("\n}\n")]


def test_the_stamp_is_a_number_from_1():
    assert int(re.search(r"#define H2_NET_BUILD_STAMP (\d+)", read(STAMP)).group(1)) >= 1


def test_the_host_tells_a_machine_that_has_loaded():
    text = read(DISTRIBUTED)
    ready = text[text.index("network_objects_client_asked(machine_index, header.count != 0);"):]
    ready = ready[:ready.index("case _distributed_message_damage_events:")]
    assert "HALO2(h2_net_stamp_send(machine_index);)" in ready
    send = function(read(STAMP), "void h2_net_stamp_send(long machine_index)")
    assert "!h2_net_kinds_on()" in send and "distributed_send_to_machine_reliably(" in send


def test_it_is_a_kind_of_the_modes_alone():
    kinds = function(read(GAME / "halo2" / "h2_net_kinds.c"), "boolean h2_net_kind(int type)")
    assert "case _distributed_message_h2_build_stamp:" in kinds
    assert "_distributed_message_h2_build_stamp = 57," in read(GAME / "network_distributed.h")


def test_a_joiner_of_another_build_leaves_and_says_why():
    text = read(STAMP)
    handle = function(text, "void h2_net_stamp_handle(")
    # (the host's word alone, on a joiner)
    assert "machine_index != NONE" in handle and "global_network_game_server_get()" in handle
    assert "h2_net_stamp_say(theirs > mine);" in handle
    say = function(text, "static void h2_net_stamp_say(boolean newer)")
    assert "Update the game to join it." in say and "Pick another game." in say
    assert "h2_net_stamp.refused = TRUE;" in handle
    client = read(ROOT / "source" / "networking" / "network_client_manager.c")
    idle = function(client, "static boolean network_game_client_idle_ingame(\n\tstruct network_game_client *client)\n{")
    assert "h2_net_stamp_refused(started);" in idle and "_error_network_failed_to_join_game" in idle


def test_a_host_from_before_the_stamp_is_left_with_a_reason():
    text = read(STAMP)
    refused = function(text, "boolean h2_net_stamp_refused(boolean started)")
    # (a started game alone, on a joiner of the modes, and a stamp heard
    # since the last load is enough)
    assert "if (!started)" in refused and "global_network_game_server_get()" in refused
    assert "network_game_is_splitscreen_local()" in refused and "h2_net_kinds_on()" in refused
    assert "H2_NET_STAMP_WAIT" in refused and "h2_net_stamp_say(FALSE);" in refused
    assert "h2_net_stamp.heard_at = system_milliseconds() | 1;" in function(text, "void h2_net_stamp_handle(")
