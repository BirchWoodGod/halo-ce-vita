#!/usr/bin/env python3
"""Compare two per-tick state traces (the chupa-state-trace format) and report
the first tick and field where they differ, plus a per-field summary.

The format (version 1; written by port/linux/game/halo2/h2_state_trace.c,
which describes every column):

    # chupa-state-trace 1
    # source=chupathingy | <another program's name>
    # game=halo1 | halo2 | halo3
    # tick_rate=30
    # map=<map name>
    tick,player,x,y,z,vx,vy,vz,yaw,pitch,body,shield,dead,weapon,mag,reserve,frags,plasmas,objects,actors,rng,h_objects,h_actors
    1234,0,12.5,-3.25,0.98,2.25,0,0,1.5708,0,1,1,0,assault rifle,32,64,2,0,312,0,0badf00d,...,...

- One row per tick per player (player = the player's absolute index, 0 first);
  a row with player -1 holds only the globals for a tick with no player unit.
  An objects trace (HALO_STATE_TRACE_OBJECTS) keys its rows by "object" (the
  object's datum index) in place of "player"; the tool takes either.
- Comment lines (#) carry key=value metadata; any other comment is ignored.
- Columns may be left out, in any order, or left empty in a row: only fields
  both traces hold are compared, so a trace from another program may give only
  what it can read (tick, player, x, y, z, body, shield ...).
- Units: world units, world units per second, radians, vitality as a
  fraction of the maximum (0..1), rounds as counts, hashes as hex text.
- Unknown extra columns are allowed and compared like the rest (as numbers
  when both values read as numbers, else as text).

Same-source traces (ours vs ours: the replay check) are compared exactly by
default. A trace pair from different sources gets the default tolerances
(TOLERANCES), or --tol FIELD=VALUE, and the hashes / counts that only this
build writes are not compared.

    python3 tools/state_trace_diff.py A.csv B.csv
    python3 tools/state_trace_diff.py ours.csv other.csv --offset -412 --fields x,y,z,body,shield
    python3 tools/state_trace_diff.py ours.csv other.csv --align auto --tol x=0.05
    python3 tools/state_trace_diff.py A.csv B.csv --json report.json

Exit status: 0 when every compared field agrees (within tolerance), 1 when
they differ, 2 on a bad trace.
"""

import argparse
import json
import math
import sys

KEY_FIELDS = ("tick", "player", "object")
ANGLE_FIELDS = ("yaw", "pitch")
# fields only this build writes (digests and counts of its own memory):
# compared between two of its traces, not against another program's
OWN_FIELDS = ("objects", "actors", "rng", "h_objects", "h_actors")
# default tolerances between different sources (ours vs another program's)
TOLERANCES = {
    "x": 0.01, "y": 0.01, "z": 0.01,
    "vx": 0.05, "vy": 0.05, "vz": 0.05,
    "yaw": 0.002, "pitch": 0.002,
    "body": 0.005, "shield": 0.005,
}


REVERT_PASS = 1000000


class TraceError(Exception):
    pass


def read_trace(path):
    """(metadata dict, columns list, {(tick, player): {field: text}})"""
    meta = {}
    columns = None
    rows = {}
    # (a game that reverts - a cinematic skip, a checkpoint revert - plays its ticks again: a row whose tick is below
    # the one before starts a new pass, and its key's tick is pass * REVERT_PASS + tick, so the passes are compared
    # each with its own and none is overwritten)
    passes = 0
    last_tick = None
    with open(path, encoding="utf-8", errors="replace") as file:
        for number, line in enumerate(file, 1):
            line = line.rstrip("\r\n")
            if not line.strip():
                continue
            if line.startswith("#"):
                body = line[1:].strip()
                if body.startswith("chupa-state-trace"):
                    meta["version"] = body.split()[-1]
                elif "=" in body:
                    key, _, value = body.partition("=")
                    meta[key.strip()] = value.strip()
                continue
            cells = [cell.strip() for cell in line.split(",")]
            if columns is None:
                columns = cells
                if "tick" not in columns or not ("player" in columns or "object" in columns):
                    raise TraceError(f"{path}: the header needs 'tick' and 'player' (or 'object')")
                second = "player" if "player" in columns else "object"
                continue
            if len(cells) != len(columns):
                raise TraceError(f"{path}:{number}: {len(cells)} cells, the header has {len(columns)}")
            row = dict(zip(columns, cells))
            try:
                tick = int(row["tick"])
                if last_tick is not None and tick < last_tick:
                    passes += 1
                last_tick = tick
                key = (passes * REVERT_PASS + tick, int(row[second] or 0))
            except ValueError:
                raise TraceError(f"{path}:{number}: tick/player not integers") from None
            rows[key] = row
    if columns is None:
        raise TraceError(f"{path}: no header row")
    meta["_key"] = "player" if "player" in columns else "object"
    meta["_reverts"] = passes
    return meta, columns, rows


def number(text):
    try:
        return float(text)
    except ValueError:
        return None


def difference(field, a, b):
    """(numeric difference or None, equal-as-text)"""
    if a == b:
        return 0.0, True
    x, y = number(a), number(b)
    if x is None or y is None:
        return None, False
    d = abs(x - y)
    if field in ANGLE_FIELDS:
        d = abs((x - y + math.pi) % (2 * math.pi) - math.pi)
    return d, False


def auto_offset(rows_a, rows_b, search, fields=("x", "y", "z")):
    """The tick offset (added to B's ticks) that best lines B's positions up
    with A's: the smallest mean distance over the ticks both have."""
    best = None
    ticks_b = sorted({tick for tick, _ in rows_b})
    if not ticks_b:
        return 0
    for offset in range(-search, search + 1):
        total = 0.0
        count = 0
        for (tick, player), row_b in rows_b.items():
            row_a = rows_a.get((tick + offset, player))
            if not row_a:
                continue
            values = [(number(row_a.get(f, "")), number(row_b.get(f, ""))) for f in fields]
            if any(x is None or y is None for x, y in values):
                continue
            total += math.sqrt(sum((x - y) ** 2 for x, y in values))
            count += 1
        if count >= 10 and (best is None or total / count < best[0]):
            best = (total / count, offset)
    return best[1] if best else 0


def compare(meta_a, cols_a, rows_a, meta_b, cols_b, rows_b, offset=0, fields=None, ignore=(), tolerances=None,
            exact=None, player_map=None):
    same_source = meta_a.get("source", "chupathingy") == meta_b.get("source", "chupathingy")
    if exact is None:
        exact = same_source
    shared = [c for c in cols_a if c in cols_b and c not in KEY_FIELDS]
    if fields:
        shared = [c for c in shared if c in fields]
    elif not same_source:
        shared = [c for c in shared if c not in OWN_FIELDS]
    shared = [c for c in shared if c not in ignore]
    tol = {} if exact else dict(TOLERANCES)
    tol.update(tolerances or {})
    summary = {f: {"compared": 0, "max": 0.0, "max_tick": None, "first": None, "over": 0} for f in shared}
    first = None
    matched = 0
    only_a = 0
    only_b = 0
    keys_b = {}
    for (tick, player), row in rows_b.items():
        player_a = player_map.get(player, player) if player_map else player
        keys_b[(tick + offset, player_a)] = row
    for key in sorted(set(rows_a) | set(keys_b)):
        row_a = rows_a.get(key)
        row_b = keys_b.get(key)
        if row_a is None:
            only_b += 1
            continue
        if row_b is None:
            only_a += 1
            continue
        matched += 1
        for field in shared:
            a, b = row_a.get(field, ""), row_b.get(field, "")
            if a == "" or b == "":
                continue
            s = summary[field]
            s["compared"] += 1
            d, equal = difference(field, a, b)
            if equal:
                continue
            over = d is None or d > tol.get(field, 0.0)
            if d is not None and d > s["max"]:
                s["max"], s["max_tick"] = d, key[0]
            if over:
                s["over"] += 1
                if s["first"] is None:
                    s["first"] = {"tick": key[0], "player": key[1], "a": a, "b": b}
                if first is None:
                    first = {"tick": key[0], "player": key[1], "field": field, "a": a, "b": b,
                             "others": [f for f in shared if f != field and row_a.get(f, "") != "" and
                                        row_b.get(f, "") != "" and difference(f, row_a[f], row_b[f])[0] != 0.0 and
                                        not difference(f, row_a[f], row_b[f])[1] and
                                        (difference(f, row_a[f], row_b[f])[0] is None or
                                         difference(f, row_a[f], row_b[f])[0] > tol.get(f, 0.0))]}
    return {"key": meta_a.get("_key", "player"), "matched": matched, "only_a": only_a, "only_b": only_b, "offset": offset, "exact": exact,
            "fields": shared, "first": first, "summary": summary}


def tick_text(tick):
    """a key's tick: 'T', or 'T (pass N)' for one played again after the game's Nth revert"""
    return f"{tick % REVERT_PASS} (pass {tick // REVERT_PASS})" if tick >= REVERT_PASS else f"{tick}"


def report(result, name_a, name_b, out=sys.stdout):
    print(f"compared {result['matched']} rows ({name_a} vs {name_b}, B ticks {result['offset']:+d}, "
          f"{'exact' if result['exact'] else 'with tolerances'}); only in A: {result['only_a']}, "
          f"only in B: {result['only_b']}", file=out)
    first = result["first"]
    if first:
        print(f"FIRST DIFFERENCE: tick {tick_text(first['tick'])} {result.get('key', 'player')} {first['player']} field {first['field']}: "
              f"A={first['a']} B={first['b']}", file=out)
        if first["others"]:
            print(f"  also differing on that row: {', '.join(first['others'])}", file=out)
    else:
        print("no difference in the compared fields", file=out)
    print(f"{'field':<10} {'rows':>7} {'over':>7} {'max diff':>12} {'at tick':>8}  first over (A / B)", file=out)
    for field, s in result["summary"].items():
        if not s["compared"]:
            continue
        f = s["first"]
        print(f"{field:<10} {s['compared']:>7} {s['over']:>7} {s['max']:>12.6g} {str(s['max_tick'] or '-'):>8}  "
              f"{'-' if not f else str(f['tick']) + ': ' + f['a'] + ' / ' + f['b']}", file=out)


def parse_tolerances(items):
    result = {}
    for item in items or []:
        for part in item.split(","):
            field, _, value = part.partition("=")
            result[field.strip()] = float(value)
    return result


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("a")
    parser.add_argument("b")
    parser.add_argument("--offset", type=int, default=0, help="added to B's ticks before matching rows")
    parser.add_argument("--align", choices=("none", "auto"), default="none",
                        help="auto: find the offset that lines B's positions up with A's (searches +-ALIGN_SEARCH)")
    parser.add_argument("--align-search", type=int, default=600)
    parser.add_argument("--fields", help="compare only these (comma separated)")
    parser.add_argument("--ignore", default="", help="never compare these (comma separated)")
    parser.add_argument("--tol", action="append", help="FIELD=VALUE[,FIELD=VALUE]: a tolerance")
    parser.add_argument("--exact", action="store_true", help="no tolerances, whatever the sources")
    parser.add_argument("--players", help="B:A player index map, e.g. 0:1,1:0")
    parser.add_argument("--json", help="also write the result here")
    args = parser.parse_args(argv)
    try:
        meta_a, cols_a, rows_a = read_trace(args.a)
        meta_b, cols_b, rows_b = read_trace(args.b)
    except (OSError, TraceError) as error:
        print(f"state_trace_diff: {error}", file=sys.stderr)
        return 2
    player_map = None
    if args.players:
        player_map = {int(b): int(a) for b, a in (pair.split(":") for pair in args.players.split(","))}
    offset = args.offset
    if args.align == "auto":
        offset = auto_offset(rows_a, rows_b, args.align_search)
    result = compare(meta_a, cols_a, rows_a, meta_b, cols_b, rows_b, offset=offset,
                     fields=set(args.fields.split(",")) if args.fields else None,
                     ignore=set(filter(None, args.ignore.split(","))), tolerances=parse_tolerances(args.tol),
                     exact=True if args.exact else None, player_map=player_map)
    if meta_a.get("_reverts") or meta_b.get("_reverts"):
        print(f"reverts (ticks played again): A {meta_a.get('_reverts', 0)}, B {meta_b.get('_reverts', 0)}")
    report(result, args.a, args.b)
    if args.json:
        with open(args.json, "w", encoding="utf-8") as file:
            json.dump(result, file, indent=1)
    if not result["matched"]:
        print("no rows in common (check the offset / players)", file=sys.stderr)
        return 1
    return 1 if result["first"] else 0


if __name__ == "__main__":
    sys.exit(main())
