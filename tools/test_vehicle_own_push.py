"""A boosting vehicle stays level and at speed for a driver who is not the host.

Extinction's Spectre boosts by a looping effect attached to it, whose
damage pushes it away from a point on it and turns it, every tick. Only the
host dealt that damage, so the driver's machine replayed each push a round
trip late and the turn grew until the vehicle flipped; and the host held a
driven vehicle to twice its tag's top speed, which a boost passes, pulling
the driver back.

Now an effect's damage part goes through network_damage_from_effect, which
marks a looping effect's push of its own vehicle (one no player owns, with
physics that accelerates, and damage that accelerates). The host marks the
aftermath event of such a push (bit 4 of its kill flags, OpenCE's bit too)
and lets the vehicle go as fast as its own ticks took it since; the
driver's machine, once its host has marked one, gives the push itself and
leaves out the marked echo of each it gave. No message changes. The source
is read for the rules; no game assets."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DAMAGE = (ROOT / "port/linux/game/network_damage.c").read_text(encoding="latin-1")
OBJECTS = (ROOT / "port/linux/game/network_objects.c").read_text(encoding="latin-1")
EFFECTS = (ROOT / "source/effects/effects.c").read_text(encoding="latin-1")


def body(text, start, end="\n}\n"):
    at = text.index(start)
    return text[at:text.index(end, at)]


def test_an_effects_damage_part_is_marked_when_it_is_a_vehicles_own_loop():
    part = EFFECTS[EFFECTS.rindex("static void effect_generate_part("):]
    assert ("network_damage_from_effect(&damage, TEST_FLAG(effect->header.flags, _effect_loop_bit) ?\n"
            "\t\t\t\teffect->object_index : NONE);") in part
    wrapper = body(DAMAGE, "void network_damage_from_effect(")
    assert "area_of_effect_cause_damage(damage, NONE);" in wrapper
    assert "vehicle_effect_damage = previous;" in wrapper
    effect = body(DAMAGE, "static boolean distributed_vehicle_effect(")
    for rule in ("object_index != owner_object_index", "vehicle->object.owner_player_index != NONE",
                 "definition->object.physics.index != NONE", "acceleration_scale > _real_epsilon",
                 "damage.instantaneous_acceleration > _real_epsilon"):
        assert rule in effect, rule


def test_the_push_bit_is_bit_4_and_only_on_an_aftermath():
    assert re.search(r"_damage_event_vehicle_push_bit = 4,", DAMAGE)
    aftermath = body(DAMAGE, "void network_damage_aftermath(")
    assert "push = !kill && distributed_vehicle_push(damage, object_index);" in aftermath
    assert "network_objects_note_own_push(object_index);" in aftermath
    assert "SET_FLAG(event->kill_flags, _damage_event_vehicle_push_bit, push);" in aftermath


def test_the_driver_predicts_only_after_a_marked_push_and_drops_each_echo_once():
    predict = body(DAMAGE, "static void distributed_push_predict(")
    assert "if (!host_marks_vehicle_pushes || !distributed_vehicle_push(damage, object_index))" in predict
    assert "damage_replay_aftermath(object_index, &own, 0, 0.0f, 0.0f, 1.0f, NONE);" in predict
    echo = body(DAMAGE, "static boolean distributed_push_was_predicted(")
    assert "host_marks_vehicle_pushes = TRUE;" in echo
    assert "push->vehicle_index = NONE;" in echo
    assert "now - push->time <= PREDICTED_PUSH_TICKS" in echo
    deals = body(DAMAGE, "boolean network_damage_deals(")
    client = deals[:deals.index("return FALSE;\n\t}")]
    assert "distributed_push_predict(damage, object_index);" in client
    events = body(DAMAGE, "void network_damage_handle_events(")
    assert ("(!TEST_FLAG(event->kill_flags, _damage_event_vehicle_push_bit) ||\n"
            "\t\t\t\t\t!distributed_push_was_predicted(&damage, event->object_index))") in events
    new_game = body(DAMAGE, "void network_damage_new_game(")
    assert "host_marks_vehicle_pushes = FALSE;" in new_game


def test_the_host_lets_a_pushed_vehicle_go_as_fast_as_its_push():
    note = body(OBJECTS, "void network_objects_note_own_push(")
    assert "pushed_time = game_time_get();" in note
    apply = body(OBJECTS, "void network_objects_apply_vehicle_predictions(")
    assert "pushed_vehicle_index != state->object_index" in apply
    assert "pushed_time <\n\t\t\t\t\t\t\tobjects_host_vehicle_predictions[player_index].accepted_host_time" in apply
    assert OBJECTS.count("objects_host_vehicle_predictions[index].pushed_vehicle_index = NONE;") == 2
