"""A unit acting on an object it no longer holds detached it from a parent it
doesn't have (source/units/units.c):

- unit_throw_grenade_release, a grenade in hand that is gone or attached to
  nothing (#2607: an MCC Workshop campaign, a crash in object_detach): taken
  as already let go;
- unit_ready_desired_weapon, a co-op client's current weapon the host's
  updates gave to another unit or dropped: not put away, the unit holds none
  and readies the one it wants."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
UNITS = (ROOT / "source" / "units" / "units.c").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


def test_a_grenade_no_longer_in_hand_is_not_detached():
    body = function(UNITS, "unit_throw_grenade_release")
    check = body.index("if (!grenade || grenade->object.parent_object_index!=unit_index)")
    assert check < body.index("object_detach(grenade_index);")
    assert "unit->unit.grenade_object_index = NONE;" in body[check:check + 120]


def test_a_weapon_no_longer_held_is_not_put_away():
    body = function(UNITS, "unit_ready_desired_weapon")
    check = body.index("if (!current_weapon || current_weapon->object.parent_object_index!=unit_index)")
    assert check < body.index("weapon_put_away(current_weapon_index, immediate)")
    assert "unit->unit.current_weapon_index = NONE;\n\t\t\tcurrent_weapon_index = NONE;" in body[check:check + 200]
