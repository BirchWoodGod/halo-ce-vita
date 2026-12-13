"""A client whose input stopped coming (its network lost for longer than the
third of a second the host holds its last input) stands still on the host,
its buttons let go. The one-shot buttons went too, so the client's input
coming back still holding one was a new press: the flashlight toggled off
again, a second grenade. The stall now keeps the one-shot (latched) buttons
held and lets go of the rest (source/game/player_queues_new.c).

The host's stall and the queue's latching are played over a few ticks with
the flashlight held through a stall, with the game's own LATCHED_CONTROL_FLAGS
rule: it fires once."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
QUEUES = (ROOT / "source" / "game" / "player_queues_new.c").read_text(encoding="utf-8")

LIGHT, JUMP = 1 << 0, 1 << 1
LATCHED = LIGHT


def stall_rule():
    start = QUEUES.index("DISTRIBUTED_INPUT_SILENCE_TICKS)\n\t\t{\n\t\t\tstruct player_action *action")
    block = QUEUES[start:QUEUES.index("\n\t\t}\n", start)]
    assert "action->throttle.i = 0.f;" in block and "action->primary_trigger = 0.f;" in block
    rule = re.search(r"action->control_flags (&= LATCHED_CONTROL_FLAGS|= 0);", block)
    assert rule, block
    return (lambda flags: flags & LATCHED) if rule.group(1).startswith("&=") else (lambda flags: 0)


def fired(inputs, stall):
    """the ticks a one-shot button fires on, as the queue's dequeue latches it"""
    latched, presses = 0, []
    for tick, (flags, stalled) in enumerate(inputs):
        if stalled:
            flags = stall(flags)
        presses.append(flags & ~latched)
        latched = flags & LATCHED
    return presses


def test_a_held_one_shot_button_fires_once_through_a_stall():
    held = [(LIGHT, False)] * 2 + [(LIGHT, True)] * 3 + [(LIGHT, False)] * 2
    presses = fired(held, stall_rule())
    assert [tick for tick, flags in enumerate(presses) if flags & LIGHT] == [0]


def test_a_held_jump_is_let_go_in_a_stall():
    held = [(JUMP, False)] * 2 + [(JUMP, True)] * 3
    presses = fired(held, stall_rule())
    assert all(not flags & JUMP for flags in presses[2:])
