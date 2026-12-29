"""Dual wielding on a Halo 3 level (port/linux/game/halo2/h2_dual_wield.c): the
Halo 2 table and rules run there too, behind a run-time check of the level,
and what is Halo 2's alone stays Halo 2's.

These read the source."""
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DUAL_WIELD = ROOT / "port" / "linux" / "game" / "halo2" / "h2_dual_wield.c"
DUAL_FP = ROOT / "port" / "linux" / "game" / "halo2" / "h2_dual_fp.c"
GAMEPLAY = ROOT / "port" / "linux" / "game" / "halo2" / "h3_gameplay.c"
PLAYER_CONTROL = ROOT / "source" / "game" / "player_control.c"


def read(path):
    return path.read_text(encoding="utf-8", errors="replace")


def function(text, start):
    body = text[text.index(start):]
    return body[:body.index("\n}\n")]


def test_active_on_a_halo2_or_a_halo3_level_only():
    text = read(DUAL_WIELD)
    assert "return h3_level_direct_loaded();" in function(text, "static boolean dw_halo3(void)")
    assert "return dw_switch_on() && (h2_scripts_level_fast() || dw_halo3());" in function(text, "static boolean dw_active(void)")


def test_the_single_wielders_empty_weapon_rule_stays_halo2s():
    text = read(DUAL_WIELD)
    assert "dw_active() && !dw_halo3() &&" in function(text, "boolean h2_dual_wield_stays_dropped(long weapon_index)")


def test_the_bumpers_are_a_halo3_levels_only():
    text = read(DUAL_WIELD)
    bumpers = function(text, "boolean h3_dual_wield_bumpers(")
    assert "if (!dw_active() || !dw_halo3() ||" in bumpers
    # (a network client asks its host, as Y's take does)
    assert "dw_network_ask(unit->unit.player_index, FALSE);" in bumpers
    hook = [line for line in read(PLAYER_CONTROL).splitlines() if "h3_dual_wield_bumpers" in line]
    assert len(hook) == 1
    assert "if (h3_level_direct_loaded() && h3_dual_wield_bumpers(" in hook[0]


def test_the_table_is_made_again_on_a_halo3_level():
    text = read(DUAL_WIELD)
    watch = function(text, "static void dw_halo3_watch(void)")
    assert "seen_generation != halo_map_generation || seen_scenario != global_scenario_index" in watch
    assert "now < seen_time" in watch
    update = function(text, "void h2_dual_wield_unit_update(long unit_index)")
    assert "if (dw_halo3())\n\t\tdw_halo3_watch();" in update
    # (a message read before any unit's update finds the table cleared too)
    handle = function(text, "void h2_dual_wield_network_handle(")
    assert handle.index("if (dw_halo3())\n\t\tdw_halo3_watch();") < handle.index("if (machine_index == NONE)")
    # (a rebuild on one machine keeps its takes' numbers: the host takes each number once)
    assert "dw_rebuild_keeping_network();" in watch
    keep = function(text, "static void dw_rebuild_keeping_network(void)\n{")
    assert keep.index("kept = dw_net;") < keep.index("h2_dual_wield_rebuild();") < keep.index("dw_net = kept;")


def test_the_left_weapon_is_drawn_in_first_person_on_both():
    assert "return answer == 1 && (h2_scripts_level_fast() || h3_level_direct_loaded());" in function(
        read(DUAL_FP), "static boolean dual_fp_on(void)")


def test_a_dual_wielders_reload_is_timed_by_the_dual_set():
    frames = function(read(GAMEPLAY), "static boolean rl_frames(")
    assert "graph->first_person_weapon_animations.count > 1" in frames
    assert "(dual_wield_left_weapon)(weapon->object.parent_object_index) != NONE" in frames
    # (weapons.c timed the reload by the held alone set: that length is the one compared)
    assert "ticks != single" in function(read(GAMEPLAY), "short h3_gameplay_reload_ticks(")
