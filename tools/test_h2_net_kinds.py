"""The distributed message kinds only Halo 2 and Halo 3 modes' games carry
(port/linux/game/halo2/h2_net_kinds.c): props (50), medals (52), emblems (53),
dual wield (55), Halo 3's appearances (60) and its equipment (62). A copy that
is not in one of those modes sends none of them and knows none of them, so a
Halo 1 game's
other machines - older builds, Custom Edition's and other projects' clients
and hosts - see what they always did.

These read the source. tools/h2_loopback_match.py --title 1 with
HALO_NET_KIND_LOG=1 shows it in a running game."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
GAME = ROOT / "port" / "linux" / "game"
DISTRIBUTED = GAME / "network_distributed.c"
KINDS = GAME / "halo2" / "h2_net_kinds.c"

MODE_KINDS = ("_distributed_message_props_states", "_distributed_message_h2_medals", "_distributed_message_h2_emblems",
              "_distributed_message_h2_dual_wield", "_distributed_message_h2_build_stamp",
              "_distributed_message_h2_boot_request",
              "_distributed_message_h3_appearance",
              "_distributed_message_h3_equipment", "_distributed_message_h3_host_migration",
              "_distributed_message_h3_forge_edits")


def read(path):
    return path.read_text(encoding="utf-8", errors="replace")


def function(text, start):
    body = text[text.index(start):]
    return body[:body.index("\n}\n")]


def test_the_kinds_are_the_modes_alone():
    text = read(KINDS)
    assert "return halo2_mode_active();" in function(text, "boolean h2_net_kinds_on(void)")
    kind = function(text, "boolean h2_net_kind(int type)")
    for name in MODE_KINDS:
        assert f"case {name}:" in kind
    held = function(text, "boolean h2_net_kind_held_back(int type)")
    assert "if (!h2_net_kind(type) || h2_net_kinds_on())\n\t\treturn FALSE;" in held
    assert "return h2_net_kind(type) && h2_net_kinds_on();" in function(text, "boolean h2_net_kind_known(int type)")


def test_every_kind_the_mode_adds_is_listed():
    # (a kind added to network_distributed.h for the modes must be gated here)
    header = read(GAME / "network_distributed.h")
    named = set(re.findall(r"(_distributed_message_(?:h2|h3|props)\w*) = \d+", header))
    assert named == set(MODE_KINDS), named


def test_no_send_passes_one_outside_the_modes():
    text = read(DISTRIBUTED)
    assert "if (distributed_held_back(type) HALO2(|| h2_net_kind_held_back(type)))" in function(text, "void distributed_send(\n")
    assert "HALO2(|| h2_net_kind_held_back(type)))\n\t\treturn;" in function(text, "void distributed_send_to_machine(\n")
    assert "HALO2(if (h2_net_kind_held_back(type)) return;) distributed_fill_header(" in \
        function(text, "void distributed_send_to_machine_reliably(\n")
    # (those three are the only ways out for a message of a kind of its own;
    # the packers are the engine's own kinds')
    for name in MODE_KINDS:
        assert not re.search(r"distributed_packer_begin\([^;]*" + name, text)


def test_a_halo_1_game_does_not_know_them():
    known = function(read(DISTRIBUTED), "static boolean distributed_kind_known(\n")
    assert "HALO2(|| h2_net_kind_known(type))" in known
    for name in MODE_KINDS:
        assert name not in known


def test_each_module_asks_too():
    halo2 = GAME / "halo2"
    assert "return h2_net_kinds_on() && !network_wire_crossplay() && game_in_progress();" in read(halo2 / "h2_emblem_net.c")
    assert "h2_medals.counting && h2_net_kinds_on() &&" in read(halo2 / "h2_medals.c")
    assert "network_wire_crossplay() || !h2_net_kinds_on())" in read(halo2 / "ragdolls_props.c")
    assert "if (!dw_active() || !h2_net_kinds_on())" in read(halo2 / "h2_dual_wield.c")
    assert "return halo2_mode_game() == 3 && !network_wire_crossplay() && game_in_progress();" in read(halo2 / "h3_appearance.c")


def test_no_two_stream_kinds_share_a_number():
    # (the connection streams carry the game's kinds and the modes' lobby
    # kinds under the same header type: two with one number would read each
    # other's entries)
    kinds = {}
    for name, value in re.findall(r"(_distributed_message_\w+) = (\d+)", read(GAME / "network_distributed.h")):
        kinds.setdefault(int(value), []).append(name)
    for path in sorted((GAME / "halo2").glob("*.[ch]")) + sorted(GAME.glob("*.[ch]")):
        for name, value in re.findall(r"\b([A-Z0-9_]*LOBBY[A-Z0-9_]*_KIND)\s*=\s*(\d+)", read(path)):
            kinds.setdefault(int(value), []).append(name)
    shared = {value: names for value, names in kinds.items() if len(set(names)) > 1}
    assert not shared, shared
