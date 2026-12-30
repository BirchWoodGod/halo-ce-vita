#!/usr/bin/env python3
"""Halo 2's battle rifle kill: 12 rounds (four bursts) with the last on the
head, 20 to the body alone, by the map files' own values.

Under pytest the counting rule is checked on its own (h2_damage_table.py's
shots: shield 70, body 45, 6 points a round), and, when the maps are given,
the counts are worked from each map's battle rifle, its bullet's damage
effect, the multiplayer Spartan's vitality and the globals' damage table, as
the Halo 2 mode reads them (h2_damage.c). A change to the readers or the
rules that moves the count fails here:

    HALO_H2_MCC_MAPS=~/mcc/halo2/h2_maps_win64_dx11 HALO_H2_XBOX_MAPS=~/halo2/maps \\
        python3 -m pytest -q tools/test_h2_br_kill.py

Run as a script with a map (or an MCC map and an Xbox map) it prints the
counts. The maps are opened read-only; nothing is written.
"""
import os
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import h2_damage_table  # noqa: E402

# the map each set is checked on (both kinds have it)
MAP = "coagulation.map"
# rounds to kill the multiplayer Spartan with the battle rifle
BODY = 20
HEAD_FINISH = 12


def test_counting_rule():
    # (the battle rifle on a Spartan by the files: 6 a round, full on the
    # shield and the body; 70 shield, 45 body. The 12th round takes the
    # shield's last 4 and goes on into the head)
    assert h2_damage_table.shots(1.0, 1.0, 6.0, 70.0, 45.0, True) == HEAD_FINISH
    assert h2_damage_table.shots(1.0, 1.0, 6.0, 70.0, 45.0, False) == BODY
    # (no damage: no count)
    assert h2_damage_table.shots(1.0, 1.0, 0.0, 70.0, 45.0, False) is None


def br_counts(path):
    rows = h2_damage_table.rows(h2_damage_table.Cache(str(path)))
    br = rows.get("battle_rifle", {})
    return br.get("hits to kill (body)"), br.get("hits to kill (head finish)")


def maps_given():
    out = []
    for variable in ("HALO_H2_MCC_MAPS", "HALO_H2_XBOX_MAPS"):
        folder = os.environ.get(variable)
        if folder and (Path(folder).expanduser() / MAP).is_file():
            out.append(Path(folder).expanduser() / MAP)
    return out


def test_br_kill_from_maps():
    import pytest

    maps = maps_given()
    if not maps:
        pytest.skip("no maps: set HALO_H2_MCC_MAPS and/or HALO_H2_XBOX_MAPS to folders with %s" % MAP)
    for path in maps:
        body, head = br_counts(path)
        assert (body, head) == (BODY, HEAD_FINISH), "%s: battle rifle %s body / %s head finish, wanted %d / %d" % (
            path, body, head, BODY, HEAD_FINISH)


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(2)
    failed = False
    for name in sys.argv[1:]:
        body, head = br_counts(name)
        print("%s: battle rifle: %s rounds to the body, %s with the last on the head" % (name, body, head))
        failed |= (body, head) != (BODY, HEAD_FINISH)
    sys.exit(1 if failed else 0)
