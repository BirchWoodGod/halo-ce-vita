"""MCC's damage flag 15 ("doesn't hurt players"): area damage spares a unit
with a player in campaign and co-op on an MCC map, so Cursed Halo's kicks
(flags 14 and 15) no longer hurt the player who throws them (#4428, #1280).

The rule is taken from port/common/mcc/game/mcc_damage.c and compiled with
stand-ins for the map, the game engine and the units. The engine's area
damage loop (source/objects/damage.c) and the co-op host's check of a
joiner's area hit (port/linux/game/network_damage.c) are checked to ask it,
and only for area damage."""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
MCC_DAMAGE = (ROOT / "port" / "common" / "mcc" / "game" / "mcc_damage.c").read_text(encoding="utf-8")
DAMAGE = (ROOT / "source" / "objects" / "damage.c").read_text(encoding="utf-8")
NETWORK_DAMAGE = (ROOT / "port" / "linux" / "game" / "network_damage.c").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^[a-z][^;\n]*\b" + name + r"\([^;{]*?\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


HARNESS = r"""
#include <stdio.h>
#include <string.h>
typedef int boolean;
#define TRUE 1
#define FALSE 0
#define NONE -1
struct damage_definition { unsigned long flags; };
struct unit_datum { struct { long player_index; } unit; };
static boolean mcc_map, multiplayer;
static struct unit_datum units[2];
static boolean mcc_cache_tags_loaded(void) { return mcc_map; }
static boolean game_engine_running(void) { return multiplayer; }
/* object 0 the player's unit, 1 an AI's unit, 2 not a unit */
static struct unit_datum *unit_try_and_get(long index) { return index < 2 ? &units[index] : NULL; }

RULE

int main(int argc, char **argv)
{
    char const *c = argv[1];
    struct damage_definition kick = { (1UL << 14) | (1UL << 15) }, plain = { 1UL << 14 };
    boolean spared;
    units[0].unit.player_index = 0;
    units[1].unit.player_index = NONE;
    mcc_map = TRUE;
    if (!strcmp(c, "kick")) spared = mcc_damage_spares_player(&kick, 0);
    else if (!strcmp(c, "no-flag")) spared = !mcc_damage_spares_player(&plain, 0);
    else if (!strcmp(c, "ai")) spared = !mcc_damage_spares_player(&kick, 1);
    else if (!strcmp(c, "not-a-unit")) spared = !mcc_damage_spares_player(&kick, 2);
    else if (!strcmp(c, "multiplayer")) { multiplayer = TRUE; spared = !mcc_damage_spares_player(&kick, 0); }
    else if (!strcmp(c, "xbox-map")) { mcc_map = FALSE; spared = !mcc_damage_spares_player(&kick, 0); }
    else return 2;
    printf("%s: %s\n", c, spared ? "as MCC" : "not as MCC");
    return spared ? 0 : 1;
}
"""


def run(tmp_path, case, fault=None):
    compiler = shutil.which("cc") or shutil.which("clang") or shutil.which("gcc")
    if not compiler:
        pytest.skip("no C compiler")
    rule = function(MCC_DAMAGE, "mcc_damage_spares_player")
    if fault:
        assert fault[0] in rule
        rule = rule.replace(fault[0], fault[1])
    source = tmp_path / "flag15.c"
    source.write_text(HARNESS.replace("RULE", rule), encoding="utf-8")
    binary = tmp_path / "flag15"
    subprocess.run([compiler, "-std=c99", "-Wall", "-Werror", "-Wno-unused-function", str(source), "-o", str(binary)], check=True)
    return subprocess.run([str(binary), case], capture_output=True, text=True)


@pytest.mark.parametrize("case", ["kick", "no-flag", "ai", "not-a-unit", "multiplayer", "xbox-map"])
def test_flag15(tmp_path, case):
    result = run(tmp_path, case)
    assert result.returncode == 0, result.stdout


@pytest.mark.parametrize("case, fault", [
    # (the flag not read: the kicks hurt their thrower again)
    ("kick", ("!(definition->flags & 0x8000u) ||", "TRUE ||")),
    # (flag 14 read as well as 15)
    ("no-flag", ("0x8000u", "0xC000u")),
    # (multiplayer spared too)
    ("multiplayer", (" || game_engine_running()", "")),
    # (every unit spared, an AI's too)
    ("ai", ("unit && unit->unit.player_index != NONE", "unit != NULL")),
])
def test_negative_control(tmp_path, case, fault):
    result = run(tmp_path, case, fault)
    assert result.returncode == 1, result.stdout


def test_area_damage_loop_asks():
    loop = function(DAMAGE, "area_of_effect_cause_damage")
    asked = loop.index("mcc_damage_spares_player(&definition->damage, object_indices[object_number])")
    assert asked < loop.index("area_of_effect_cause_damage_to_object(")
    # (direct hits and melee never read it)
    assert DAMAGE.count("mcc_damage_spares_player(") == 1


def test_coop_host_asks_for_area_hits_only():
    valid = function(NETWORK_DAMAGE, "distributed_report_valid")
    match = re.search(r"if \(area && !melee && !collision &&\s*mcc_damage_spares_player\(", valid)
    assert match
    # (quietly: no mark against the joiner)
    assert "damage_report_refused_quietly = TRUE;" in valid[match.end():match.end() + 400]
    assert NETWORK_DAMAGE.count("mcc_damage_spares_player(") == 1
