"""Two network co-op client crashes over objects off the map.

The host deleting a unit in a structure BSP the client has not loaded: the
client drops its weapons and puts out its riders where it was, outside the
client's BSP, in no cluster but still active, and the next update read the
map they aren't in. They are made inactive there now, until the host's next
word on them (port/linux/game/network_objects.c: distributed_client_delete).

A script's attach resent to a client that joined later, of an item the
client holds off the map (an inventory named it carried): an item in a
unit's inventory here is left to that unit's next inventory, any other is
put back on the map, seen, then attached (port/linux/game/network_coop.c:
client_apply_attach)."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OBJECTS = (ROOT / "port" / "linux" / "game" / "network_objects.c").read_text(encoding="utf-8")
COOP = (ROOT / "port" / "linux" / "game" / "network_coop.c").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


def test_what_a_deleted_unit_lets_go_of_off_the_map_rests():
    rest = function(OBJECTS, "distributed_client_rest_off_map")
    assert "object->object.location.cluster_index == NONE" in rest and "object_deactivate(object_index);" in rest
    assert "object->object.parent_object_index == NONE" in rest
    delete = function(OBJECTS, "distributed_client_delete")
    drop = delete.index("unit_network_drop_weapon(object_index, weapon_slot);")
    assert delete.index("distributed_client_rest_off_map(weapon_index);") > drop
    seat = delete.index("unit_exit_seat_end(child_index);")
    assert delete.index("distributed_client_rest_off_map(child_index);") > seat


def test_a_resent_attach_of_an_item_held_off_the_map():
    attach = function(COOP, "client_apply_attach")
    held = attach.index("!TEST_FLAG(child->object.flags, _object_connected_to_map_bit)")
    skipped = attach.index("_item_attached_to_unit_bit))\n\t\t\t{\n\t\t\t\treturn;")
    shown = attach.index("object_reconnect_to_map(child_index, NULL);")
    assert held < skipped < shown < attach.index("object_set_visibility(child_index, TRUE);") < \
        attach.index("objects_scripting_attach(")
    # a detach is as it was
    assert "if (event->type == _coop_detach)\n\t\tobjects_scripting_detach(parent_index, child_index);" in attach
