"""A Halo 3 level: scenery and machines broken before a machine loaded
(port/linux/game/network_damage.c, the end of its Halo 2 mode block).

A static target's damage reaches the other machines as an event when it is
dealt. A machine that loads later was sent none of the earlier ones, so its
copies stayed whole where the host's were hurt or dead. The host now sends a
machine that reports it has loaded each such target's damage flags and
vitality, as a static event marked as a state, and the machine sets its copy
to that.

network_damage.c and network_distributed.c serve Halo 1 and Halo 2 games
too. The new code must be compiled only with the modes, ask for a Halo 3
level on both sides, send nothing a build without the mark would replay as
damage, and leave the lines of a build without the modes where they were.

These read the source."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DAMAGE = (ROOT / "port/linux/game/network_damage.c").read_text(encoding="latin-1")
DISTRIBUTED = (ROOT / "port/linux/game/network_distributed.c").read_text(encoding="latin-1")


def function(text, name):
    """the body of the function, from its name at a line's start to the
    first closing brace at a line's start"""
    start = re.search(r"^(?:static )?\w[\w ]*\b%s\(\n" % re.escape(name), text, re.M)
    assert start, name
    return text[start.start():text.index("\n}\n", start.start())]


def mode_block():
    """the file's last block compiled with the modes only"""
    start = DAMAGE.rindex("#ifdef HALO_HALO2")
    assert DAMAGE.rstrip().endswith("#endif")
    return DAMAGE[start:]


def test_the_code_is_in_the_modes_block_at_the_files_end():
    block = mode_block()
    for name in ("h3_static_state_send_all", "h3_static_state_take"):
        assert name + "(\n" in block
        assert name + "(\n" not in DAMAGE[:len(DAMAGE) - len(block)]


def test_the_lines_outside_the_block_use_it_through_the_modes_macro_only():
    outside = DAMAGE[:len(DAMAGE) - len(mode_block())]
    lines = [line for line in outside.splitlines() if "h3_static_state" in line or "_damage_event_static_state_bit" in line]
    assert len(lines) == 2
    for line in lines:
        at = min(line.index(name) for name in ("h3_static_state", "_damage_event_static_state_bit") if name in line)
        assert "HALO2(" in line[:at]
    uses = [line for line in DISTRIBUTED.splitlines() if "h3_static_state_send_all" in line]
    assert len(uses) == 1
    assert "HALO2(" in uses[0][:uses[0].index("h3_static_state_send_all")]


def test_the_host_sends_on_a_halo_3_level_only_and_no_damage():
    body = function(mode_block(), "h3_static_state_send_all")
    guard = body[:body.index("object_iterator_new")]
    assert "_game_connection_network_server" in guard and "h3_level_direct_loaded()" in guard
    # (no damage definition: a build that does not know the mark drops the
    # event before anything is dealt, distributed_damage_to_data)
    assert "event->damage.definition_index = NONE;" in body
    assert "event->kill_flags = FLAG(_damage_event_static_state_bit);" in body
    assert "distributed_send_to_machine_reliably(machine_index" in body
    drop = function(DAMAGE, "distributed_damage_to_data")
    assert "tag_index_is_group(damage->definition_index, DAMAGE_EFFECT_DEFINITION_TAG)" in drop


def test_a_client_takes_a_state_on_a_halo_3_level_only_and_never_replays_it():
    body = function(mode_block(), "h3_static_state_take")
    mark = body.index("_damage_event_static_state_bit")
    level = body.index("h3_level_direct_loaded()")
    write = body.index("object->object.damage_flags =")
    assert mark < level < write
    # (an event with the mark is the state's whether taken or not: TRUE,
    # and the caller goes on to the next event)
    assert body.count("return FALSE;") == 1 and body.index("return FALSE;") < level
    assert "static_target(object_index)" in body
    handler = function(DAMAGE, "network_damage_handle_events")
    hook = handler.index("HALO2(if (h3_static_state_take(event)) continue;)")
    assert hook < handler.index("distributed_damage_to_data(&event->damage, &damage)")


def test_the_mark_is_a_spare_bit_of_the_kill_flags():
    flags = DAMAGE[DAMAGE.index("/* struct distributed_damage_event kill flags */"):]
    flags = flags[:flags.index("};")]
    used = len(re.findall(r"_damage_event_\w+_bit", flags))
    assert used < 7
    assert "enum { _damage_event_static_state_bit = 7 };" in DAMAGE
