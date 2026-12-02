#!/usr/bin/env python3
"""compare.py OURS.jsonl REAL.jsonl [-o FILE]: the same range test in this engine and in the real Halo 2 engine
(H2EK halo2_tag_test), one row per test and measure; the ratio is ours / real.

Tests are matched on (kind, weapon, target) for fire tests, (vehicle, speed, dir) for crashes and (a, b) for
AI fights. A test run more than once in a file is averaged. Measures every engine reports (see README.md):
  fire   hit_pull_rate        the share of trigger pulls that took anything off the target (hit registration)
         shield_frac_per_pull the target's shield taken per pull, as a share of its maximum
         body_frac_per_pull   the same for its body
         pulls_to_kill, ttk_s  (ttk mode) taps and seconds to kill from full
         round_hit_rate, shield_per_round   ours only: per fired round (the real engine has no round log in AI mode)
  crash  damage_fraction      the vehicle's body taken (of its maximum) after the impact
  ai     winner, first_death_s, a_living, b_living
"""
import json, sys, collections

FIRE = ("hit_pull_rate", "shield_frac_per_pull", "shield_pts_per_pull", "body_frac_per_pull", "body_pts_per_pull", "pulls_to_kill", "ttk_s", "round_hit_rate", "rounds_per_pull", "aim_landed")
CRASH = ("damage_fraction", "min_health")
AI = ("first_death_s", "a_living", "b_living")

def load(path):
    rows = collections.defaultdict(list)
    for ln in open(path):
        ln = ln.strip()
        if not ln.startswith("{"): continue
        d = json.loads(ln)
        k = d.get("kind")
        if k == "fire": key = ("fire", d["weapon"], d["target"], d.get("mode", ""))
        elif k == "crash": key = ("crash", d["vehicle"], d["speed"], d["dir"])
        elif k == "ai": key = ("ai", d["a"], d["b"], "")
        else: continue
        rows[key].append(d)
    return rows

def points(rows, ours_rows, m):
    """shield / body points per pull: the fraction per pull times the maximum our engine reports for that target (the same tag in both)"""
    mx = mean(ours_rows, "max_shield" if m == "shield_pts_per_pull" else "max_body")
    fr = mean(rows, "shield_frac_per_pull" if m == "shield_pts_per_pull" else "body_frac_per_pull")
    return fr * mx if fr is not None and mx else None

def mean(rows, m):
    v = [float(r[m]) for r in rows if isinstance(r.get(m), (int, float))]     # (a bool is a 0 or 1)
    return sum(v) / len(v) if v else None

def fmt(x):
    return "-" if x is None else ("%.3f" % x if abs(x) < 10 else "%.1f" % x)

def main():
    a = [x for x in sys.argv[1:] if not x.startswith("-o")]
    out = sys.argv[sys.argv.index("-o") + 1] if "-o" in sys.argv else None
    ours, real = load(a[0]), load(a[1])
    lines = ["| test | measure | ours | real | ours / real |", "|---|---|---|---|---|"]
    for key in sorted(set(ours) | set(real), key=str):
        o, r = ours.get(key, []), real.get(key, [])
        name = "%s %s %s%s" % (key[0], key[1], key[2], (" " + str(key[3])) if key[3] else "")
        if key[0] == "fire" and (o or r):
            name += " (%s wu)" % (o or r)[0].get("dist")
        errs = [x["error"] for x in r if x.get("error")]
        if errs: lines.append("| %s | real engine | | %s | |" % (name, errs[0]))
        measures = FIRE if key[0] == "fire" else CRASH if key[0] == "crash" else AI
        for m in measures:
            if m.endswith("_pts_per_pull"): vo, vr = points(o, o, m), points(r, o, m)
            else: vo, vr = mean(o, m), mean(r, m)
            if vo is None and vr is None: continue
            ratio = "-" if not vo or not vr else "%.2f" % (vo / vr)
            lines.append("| %s | %s | %s | %s | %s |" % (name, m, fmt(vo), fmt(vr), ratio))
        if key[0] == "ai":
            lines.append("| %s | winner | %s | %s | |" % (name, ",".join(sorted({x.get("winner", "?") for x in o})) or "-", ",".join(sorted({x.get("winner", "?") for x in r})) or "-"))
    text = "\n".join(lines) + "\n"
    print(text)
    if out: open(out, "w").write(text)

if __name__ == "__main__":
    if len(sys.argv) < 3: sys.exit(__doc__)
    main()
