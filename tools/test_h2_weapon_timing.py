#!/usr/bin/env python3
"""Halo 2 weapon timing: the fire recovery after a burst or a single shot and
the heat lost while overheated, as Halo 2's weapon update has them.

Under pytest these read the source (the hooks into items/weapons.c are
HALO2(...) hooks, so a build without Halo 2 mode is unchanged; the timing
rules are the ones written down below). Run as a script it plays a Halo 2
multiplayer map as a local game with the test probe (h2_spec_probe.c),
taps each weapon's trigger and checks the ticks between shots and the
overheat's length:

    python3 tools/test_h2_weapon_timing.py --game build/macos/ChupathingyCE.app/Contents/MacOS/chupathingy \\
        --h2-maps ~/mcc/halo2/maps --halo-maps ~/halo/maps --work /tmp/h2timing

Its copy gets its own HOME, save, log and data folders under --work (links to
the maps, nothing copied); nothing reaches the network (a local split screen
game, no game list, no map repositories). Exit code 1 on a mismatch.

The rules (Halo 2's barrel): a burst or a single shot is seen over the tick
after its last round; then a hard recovery of floor((1 - soft) x 30 x
recovery) ticks (a carried fraction adds a tick when it reaches one; at
least a tick), a soft recovery of the rest of floor(30 x recovery), and the
next round the tick after. While overheated the heat falls at the weapon's
overheated rate where it has one.
"""
import argparse
import math
import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BURST = ROOT / "port" / "linux" / "game" / "halo2" / "h2_burst.c"
WEAPONS = ROOT / "source" / "items" / "weapons.c"
BIPEDS = ROOT / "source" / "units" / "bipeds.c"
SPEC_PLAY = ROOT / "port" / "linux" / "game" / "halo2" / "h2_spec_play.c"
PROJECTILES = ROOT / "source" / "items" / "projectiles.c"
H2_PROJECTILES = ROOT / "port" / "linux" / "game" / "halo2" / "h2_projectiles.c"


def read(path):
    return path.read_text(encoding="latin-1")


def recovery_interval(recovery, soft=0.0, owed=0):
    """ticks from a burst's or shot's last round to the next pull's first"""
    total = recovery * 30.0
    hard = math.floor((1.0 - soft) * total)
    rest = math.floor(total) - hard
    return 2 + max(hard + owed, 1) + rest


def test_the_rule_gives_halo_2s_numbers():
    # (battle rifle: 3 rounds 2 ticks apart, recovery 0.26 s -> bursts 13 or
    # 14 ticks apart, as the retail game: spec h2 weapons W-6)
    assert 4 + recovery_interval(0.26) == 13
    assert 4 + recovery_interval(0.26, owed=1) == 14
    assert recovery_interval(0.10) == 5          # magnum
    assert recovery_interval(0.14, soft=0.8) == 7  # carbine
    assert recovery_interval(0.05, soft=1.0) == 4  # plasma pistol
    assert recovery_interval(0.50) == 17         # sniper rifle
    assert recovery_interval(1.00) == 32         # shotgun


def test_the_source_has_the_rule():
    text = read(BURST)
    assert "floorf((1.0f - soft) * total)" in text
    assert "2 + MAX(hard, 1) + rest" in text
    assert "HALO_H2_RECOVERY_OLD" in text
    assert "real h2_weapon_heat_loss(long weapon_index, real heat_loss)" in text
    assert "overheated_heat_loss / TICKS_PER_SECOND" in text


def test_the_heat_hook_is_a_halo2_hook():
    for name in ("h2_weapon_heat_loss", "h2_burst_trigger_note"):
        lines = [line for line in read(WEAPONS).splitlines() if name in line]
        assert lines, f"items/weapons.c does not call {name}"
        for line in lines:
            assert line.index("HALO2(") < line.index(name), line


def soft_window(recovery, soft, owed=0):
    """the ticks after the last round in which a press is kept (Halo 2's
    trigger hands it to a barrel in its soft recovery)"""
    total = recovery * 30.0
    hard = math.floor((1.0 - soft) * total) + owed
    start = 2 + max(hard, 1)
    return range(start, recovery_interval(recovery, soft, owed))


def test_a_let_go_paced_trigger_is_ready_after_its_recovery():
    # (the plasma rifle: no recovery of its own, so a pull 3 ticks after
    # the last bolt when let go the tick after it)
    assert recovery_interval(0.0) == 3
    text = read(BURST)
    assert "h2_paced_fields" in text and "HALO_H2_AI_TAP_RATE_OLD" in text


def test_a_press_in_the_soft_recovery_is_kept():
    assert list(soft_window(0.14, 0.8)) == [3, 4, 5, 6]   # carbine
    assert list(soft_window(0.05, 1.0)) == [3]            # plasma pistol
    assert list(soft_window(0.10, 0.0)) == []             # magnum: none
    text = read(BURST)
    assert "void h2_burst_trigger_note(long weapon_index, short trigger_index, boolean down)" in text
    assert "H2_RECOVERY_PENDING_BIT" in text


# ---------- the game run

PROBE_LINE = re.compile(r"chupathingyce: probe (\d+):.*\| w\d+ ([a-z_]+) ld (-?\d+) tot (-?\d+) .*\| heat ([0-9.-]+) oh (-?\d+) age ([0-9.-]+)")


SWORD = ROOT / "port" / "linux" / "game" / "halo2" / "h2_sword.c"


def lunge_dash_ticks(distance, airborne=False):
    """the sword's dash before its strike begins: Halo 2's lunge hands over
    to the strike 0.15 s (0.22 s from a jump) before it reaches him, and
    gives up after 2 s"""
    dash = min(math.ceil((distance - 0.9) / 0.4), 60) if distance > 0.9 else 0
    return max(dash - (7 if airborne else 5), 0)


def test_the_lunge_ends_short_of_him():
    assert lunge_dash_ticks(4.53) == 5      # (was 10)
    assert lunge_dash_ticks(3.53) == 2      # (was 7)
    assert lunge_dash_ticks(2.52) == 0      # (was 5)
    assert lunge_dash_ticks(5.5, airborne=True) == 5
    text = read(SWORD)
    assert "SWORD_MAXIMUM_DASH_TICKS = 60" in text
    assert "SWORD_LUNGE_SHORT_TICKS = 5" in text and "SWORD_LUNGE_SHORT_AIRBORNE_TICKS = 7" in text
    assert "HALO_H2_LUNGE_END_OLD" in text


def lunge_ease_ticks(gap):
    """the updates Halo 2's lunge ease takes over GAP (wu between the two
    bodies) to a body that stands still: its top 0.375 of the gap, at most
    12 wu/s for a sword; up a third of it an update, held, then down a
    quarter of the way to a walk an update from its braking distance or
    four updates before its time (13 + the gap past the climb and fall at
    the top); over when they touch or less than half an update is left
    once braking"""
    top, slow = max(min(gap * 0.375, 12 / 30), 0.001), 0.75 / 30
    time = int(13 + max(gap - 3 * top, 0) / top)
    count, braking, speed, fall, ticks = 0, False, 0.0, 0.0, 0
    while ticks < 60:
        if gap <= 0.002 or count >= time + 6 or (braking and gap < 0.5 * top):
            break
        if not braking and (1.5 * (speed - top / 3) > gap or time - count <= 4):
            braking, fall = True, max(speed - slow, slow) * 0.25
        speed = max(speed - fall, 0.0) if braking else min(speed + top / 3, top) if count < 5 else speed
        count += 1
        if speed <= 0.001:
            break
        gap -= min(speed, gap)
        ticks += 1
    return ticks


def test_the_sword_dash_is_the_lunge_ease():
    # (the dash climbs to 12 wu/s over three updates and brakes before him,
    # where it ran at 12 wu/s from its first update)
    assert lunge_ease_ticks(1.0) == 4
    assert lunge_ease_ticks(2.0) == 6
    assert lunge_ease_ticks(3.0) == 9
    assert lunge_ease_ticks(5.0) == 14
    text = read(SWORD)
    assert "#define SWORD_DASH_GAP_SHARE 0.375f" in text and "#define SWORD_DASH_STEP (12.0f / 30.0f)" in text
    assert "ease->duration = (short)(13.0f + MAX(gap - 3.0f * ease->peak, 0.0f) / ease->peak);" in text
    assert "HALO_H2_SWORD_DASH_OLD" in text


def melee_ready(frames, key, end):
    """ticks from a player's strike to the next: its end frame (or its
    whole length without one), and half a second after its blow"""
    ready = end if 0 <= end < frames else frames
    return max(ready, key + 15)


def test_melee_ready_again_by_the_strikes_frames():
    # (frames, blow, end frame of each first-person strike in the MCC maps)
    assert melee_ready(32, 3, 13) == 18     # shotgun (was 24)
    assert melee_ready(35, 4, 20) == 20     # sniper rifle (was 27)
    assert melee_ready(30, 5, 20) == 20     # battle rifle (was 23)
    assert melee_ready(30, 6, 25) == 25     # SMG (was 23)
    assert melee_ready(35, 5, -1) == 35     # rocket launcher (was 27)
    line = next(line for line in read(BIPEDS).splitlines() if "h2_spec_play_melee_ready" in line)
    assert line.index("HALO2(") < line.index("h2_spec_play_melee_ready"), line
    text = read(SPEC_PLAY)
    assert "boolean h2_spec_play_melee_ready(long biped_index)" in text
    assert "HALO_H2_MELEE_READY_OLD" in text


def blend_updates(seconds):
    """Halo 2's blend counter: its seconds in updates, rounded, less the one it starts at"""
    return max(int(seconds * 30.0 + 0.5), 1) - 1


def test_the_first_person_blends_are_halo_2s_counts():
    # (h2_dual_fp.c h2_fp_blend_frames: melee and reloads 0.1335 s, the rest
    # - the grenade throw, posing, idle - 0.267 s; put_away is the Xbox's
    # measured 6, fire and ready are cuts)
    assert blend_updates(0.1335) == 3
    assert blend_updates(0.267) == 7
    text = read(ROOT / "port" / "linux" / "game" / "halo2" / "h2_dual_fp.c")
    assert "return kind == 0 ? 0 : kind == 1 ? 3 : kind == 3 ? 6 : 7;" in text


def test_a_bolt_not_a_players_is_slower():
    # ("faster when owned by player": 1.5 times for a player's shot, the
    # difficulty's rate of fire value for anyone else's)
    lines = [line for line in read(PROJECTILES).splitlines() if "h2_projectile_owner_speed" in line]
    assert lines, "items/projectiles.c does not call h2_projectile_owner_speed"
    for line in lines:
        assert line.index("HALO2(") < line.index("h2_projectile_owner_speed"), line
    text = read(H2_PROJECTILES)
    assert "game_difficulty_get_value(_game_difficulty_value_rate_of_fire) / 1.5f" in text
    assert "unit.player_index != NONE" in text


def probe_script(path):
    lines = ["50 trace 3000"]
    tick = 60
    weapons = ["battle_rifle", "magnum", "covenant_carbine", "sniper_rifle"]
    for weapon in weapons:
        lines.append(f"{tick} cmd @weapon 0 {weapon}")
        tick += 40
        # (presses held all but one tick of every 4, then of every 5: the
        # first tick a round may go is a held one in one of the two)
        for period in (4, 5):
            for _ in range(18 if weapon != "sniper_rifle" else 30):
                lines.append(f"{tick} hold 1 {period - 1}")
                tick += period
            tick += 40
    # (the melee button tapped every other tick: a strike as soon as the
    # last one lets the next begin)
    for weapon in ("shotgun", "sniper_rifle"):
        lines.append(f"{tick} cmd @weapon 0 {weapon}")
        tick += 40
        for _ in range(25):
            lines.append(f"{tick} hold 16 1")
            tick += 2
        tick += 40
    tap_start = tick
    # (two one-tick taps, the second 3..7 ticks after the first: the carbine
    # keeps it and fires 7 after its first shot)
    lines.append(f"{tick} cmd @weapon 0 covenant_carbine")
    tick += 40
    for gap in range(3, 8):
        lines.append(f"{tick} hold 1 1")
        lines.append(f"{tick + gap} hold 1 1")
        tick += 40
    lines.append(f"{tick} cmd @weapon 0 plasma_rifle")
    tick += 40
    # (one-tick taps every 3 ticks: Halo 2's let-go barrel is idle again 2
    # ticks after it is let go, so every tap fires - not a round's time at
    # 6 to 9 rounds a second)
    pr_taps = tick
    for _ in range(6):
        lines.append(f"{tick} hold 1 1")
        tick += 3
    tick += 90
    lines.append(f"{tick + 60} hold 1 150")
    # (a plasma rifle bolt the player's, then no one's: 1.5 times Halo 2's
    # speed, then the difficulty's)
    lines.append(f"{tick + 400} fire weapons\\plasma_rifle+bullet+2 1")
    lines.append(f"{tick + 420} fire weapons\\plasma_rifle+bullet+2 0")
    path.write_text("\n".join(lines) + "\n")
    return tick + 500, tap_start, pr_taps


def run(args):
    work = Path(args.work)
    for name in ("home", "save", "logs", "shots", "data"):
        (work / name).mkdir(parents=True, exist_ok=True)
    data = work / "data"
    for link, target in (("maps", args.halo_maps), ("maps_halo2", args.h2_maps)):
        if not (data / link).exists():
            os.symlink(target, data / link)
    end, tap_start, pr_taps = probe_script(work / "probe.txt")
    env = {
        "PATH": os.environ.get("PATH", "/usr/bin:/bin"), "HOME": str(work / "home"),
        "HALO_DATA_ROOT": str(data), "HALO_SAVE_ROOT": str(work / "save"),
        "HALO_LOG_ROOT": str(work / "logs"), "HALO_SCREENSHOT_DIR": str(work / "shots"),
        "HALO_NET_ONLINE": "false", "HALO_NET_BROWSER": "http://127.0.0.1:9",
        "HALO_MAP_REPOSITORIES": "http://127.0.0.1:9", "HALO_NET_MAPS_URL": "",
        "HALO_UPDATE_AUTO": "false", "HALO_NET_LIST_GAMES": "false", "HALO_NET_ALLOW_UPNP": "false",
        "HALO_NET_REPORT_GAMES": "false", "HALO_NET_REPORT_EVENTS": "false",
        "HALO_PACK_MENUS": "halo2", "HALO_NETWORK_TEST": f"local:{args.map}:slayer",
        "HALO_TEST_COMMANDS": f"L{end}:@exit", "HALO_EXIT_AFTER": str(end + 200),
        "HALO_H2_PROBE": str(work / "probe.txt"), "HALO_WINDOW_SIZE": "1280x720",
        "HALO_H2_SPEC_PLAY_LOG": "1",
    }
    subprocess.run([args.game], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                   timeout=args.timeout, check=False)
    log = (work / "logs" / "debug.txt").read_text(errors="replace")
    rows = [PROBE_LINE.search(line) for line in log.splitlines()]
    melees = {}
    for m in re.finditer(r"h2 spec play (\d+): melee starts: ([a-z_]+),", log):
        melees.setdefault(m[2], []).append(int(m[1]))
    rows = [(int(m[1]), m[2], int(m[3]), float(m[5]), int(m[6]), float(m[7])) for m in rows if m]
    shots = {}
    previous = None
    for tick, weapon, loaded, heat, overheated, age in rows:
        if previous and previous[1] == weapon and loaded < previous[2]:
            shots.setdefault(weapon, []).append(tick)
        previous = (tick, weapon, loaded)
    failures = []

    def gaps(weapon):
        ticks = shots.get(weapon, [])
        return [b - a for a, b in zip(ticks, ticks[1:])]

    def expect(name, value, low, high):
        ok = value is not None and low <= value <= high
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {value} (want {low}..{high})")
        if not ok:
            failures.append(name)

    br = [g for g in gaps("battle_rifle") if g > 2]
    expect("battle rifle: fewest ticks from a burst's last round to the next", min(br) + 4 if br else None, 13, 13)
    for weapon, want in (("magnum", recovery_interval(0.10)), ("covenant_carbine", recovery_interval(0.14, soft=0.8)),
                         ("sniper_rifle", recovery_interval(0.50))):
        g = [x for x in gaps(weapon) if x < 40]
        expect(f"{weapon}: fewest ticks between shots", min(g) if g else None, want, want)
    taps = [t for t in shots.get("covenant_carbine", []) if t > tap_start]
    pairs = [b - a for a, b in zip(taps, taps[1:]) if b - a < 20]
    expect("carbine: quick taps kept, shots of a pair apart", sorted(set(pairs)) if pairs else None, [7], [7])
    expect("carbine: pairs fired", len(pairs), 5, 5)
    aged = [(tick, age) for tick, weapon, _, _, _, age in rows if weapon == "plasma_rifle" and pr_taps <= tick < pr_taps + 40]
    bolts = [b[0] for a, b in zip(aged, aged[1:]) if b[1] > a[1] + 1e-4]
    expect("plasma rifle: bolts from six taps 3 ticks apart", len(bolts), 6, 6)
    hot = [(tick, overheated) for tick, weapon, _, _, overheated, _ in rows if weapon == "plasma_rifle"]
    began = next((t for t, o in hot if o == 1), None)
    ended = next((t for t, o in hot if began is not None and t > began and o == 0), None)
    # (from at most 1.0 to below 0.1 at 0.35 a second: 77 ticks, not 32 at 0.85)
    expect("plasma rifle: ticks overheated", ended - began if began and ended else None, 74, 80)
    for weapon, want in (("shotgun", 18), ("sniper_rifle", 20)):
        starts = melees.get(weapon, [])
        between = [b - a for a, b in zip(starts, starts[1:])]
        expect(f"{weapon}: ticks from a strike to the next", min(between) if between else None, want, want)
    fired = {int(m[1]): float(m[2]) for m in re.finditer(r"h2 probe: fire \S+ \S+ \S+ owned (\d): speed ([0-9.]+)", log)}
    expect("plasma rifle bolt: a player's, world units a second", fired.get(1), 20.9, 21.1)
    expect("plasma rifle bolt: no one's, at the difficulty's", fired.get(0), 13.9, 14.1)
    return 1 if failures else 0


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--game", required=True)
    parser.add_argument("--h2-maps", required=True)
    parser.add_argument("--halo-maps", required=True)
    parser.add_argument("--work", required=True)
    parser.add_argument("--map", default="lockout")
    parser.add_argument("--timeout", type=int, default=600)
    sys.exit(run(parser.parse_args()))


if __name__ == "__main__":
    main()


def reload_rounds_in(frames, key):
    """the update after a reload's start its rounds go in: the first-person
    reload animation's key frame, its end without one (this engine counts
    one less)"""
    return (key if 0 < key < frames else frames) - 1


def test_the_reload_puts_its_rounds_in_at_the_key_frame():
    # (Lockout's animations and the counts measured on retail)
    measured = {"battle_rifle": (58, 0, 57), "smg": (50, 0, 49), "magnum": (47, 0, 46), "sniper_rifle": (72, 0, 71),
                "brute_shot": (95, 0, 94), "needler": (64, 44, 43), "covenant_carbine": (69, 62, 61)}
    for name, (frames, key, ticks) in measured.items():
        assert reload_rounds_in(frames, key) == ticks, name
    text = read(SPEC_PLAY)
    assert "static boolean spec_first_person_frames(long weapon_index, short type, short *frames, short *key)" in text
    assert "short at = key > 0 && key < frames ? key : frames;" in text
    assert "HALO_H2_RELOAD_KEY_OLD" in text


H2_WEAPONS = ROOT / "port" / "linux" / "game" / "halo2" / "h2_weapons.c"


def test_the_ready_ends_at_its_type_4_frame():
    # (the SMG on Lockout: its ready's type 4 frame 15 of 19; the first round 16 updates after it is in hand, was 20)
    text = read(SPEC_PLAY)
    assert "static short spec_ready_interrupt_frame(long weapon_index, short *frames, short *key)" in text
    assert "weapon->weapon.state_timer = interrupt;" in text and "HALO_H2_READY_INTERRUPT_OLD" in text
    weapons = read(H2_WEAPONS)
    assert "else if (h2w_read_short(cache, events + 4 * e) == 4)" in weapons
    assert "offsetof(struct animation, unused_rotation)" in weapons


def foot_look(raw, held, function=(0.0, 0.05, 0.1, 0.25, 0.58, 1.0), yaw_rate=120.0, peg=0.85, time=0.8, scale=2.5):
    """Halo 2's look on foot, degrees an update, from the globals (MCC's
    by default): the raw stick past its dead quarter through the look
    function, times the yaw rate; from the pegging threshold it grows to
    SCALE times over TIME seconds held (HELD updates)"""
    stick = min(max((raw - 0.25) / 0.75, 0.0), 1.0)
    position = stick * (len(function) - 1)
    index = min(int(position), len(function) - 1)
    value = function[index] + (function[min(index + 1, len(function) - 1)] - function[index]) * (position - index)
    grow = 1.0 + (scale - 1.0) * min(held / (time * 30), 1.0) if stick >= peg else 1.0
    return value * yaw_rate / 30 * grow


def test_the_look_on_foot_is_the_globals():
    # (the measured table: full stick 4.0 + 0.26 an update to 10; 0.9 3.2 to 7.1; 0.75 1.36; 0.5 0.31)
    assert round(foot_look(1.0, 0), 2) == 4.0 and round(foot_look(1.0, 1), 2) == 4.25 and round(foot_look(1.0, 24), 2) == 10.0
    assert round(foot_look(0.9, 0), 2) == 2.88 and round(foot_look(0.9, 24), 2) == 7.2
    assert round(foot_look(0.75, 0), 2) == 1.44
    assert round(foot_look(0.5, 0), 2) == 0.33
    assert foot_look(0.25, 0) == 0.0
    text = read(SPEC_PLAY)
    assert "static boolean spec_foot_look_from_globals(real raw, real *held, real share, real *rate)" in text
    assert "HALO_H2_FOOT_LOOK_TABLE" in text
