#!/usr/bin/env python3
"""Whether a Halo 2 loopback match's copies agree on the loose props.

Run a match with tools/h2_loopback_match.py, giving the server and the
clients the same "@props hash" ticks (and "@props list" ticks) in
HALO_TEST_COMMANDS, and blows on the server: "@props boomat x y z" (a frag),
"@props ram x y yaw speed" (the nearest Warthog driven at a spot),
"@props push NAME n vx vy vz" (a push, as a player's). Then:

    python3 tools/h2_props_sync_check.py WORK [--list-tick N ...]

WORK is the match's --work folder (server/out.log, client-N/out.log). For
each client it prints how many hash ticks agree with the server's, how far
behind the client's moving props are (in ticks), and for each list tick each
prop the copies place differently. Exit 1 when a list differs: props at rest
must agree to the wire's precision on every copy.
"""
import argparse
import collections
import glob
import os
import re
import sys

HASH = re.compile(r"props hash: (\w+), \d+ props, \d+ ever moved, tick (\d+)")
LIST = re.compile(r"props list: (\d+) \S+ (\S+) (\S+) at (\S+) (\S+) (\S+) forward (\S+) (\S+) (\S+) up (\S+) (\S+) (\S+)")


def hashes(path):
    with open(path, errors="replace") as f:
        return {int(m.group(2)): m.group(1) for m in HASH.finditer(f.read())}


def props_list(path, tick):
    found, on = {}, False
    with open(path, errors="replace") as f:
        for line in f:
            if "test command at tick %d: @props list" % tick in line:
                on = True
                continue
            if not on:
                continue
            m = LIST.search(line)
            if m:
                found[int(m.group(1))] = (m.group(2), [float(x) for x in m.groups()[3:]])
            elif "props hash" in line:
                break
    return found


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("work")
    parser.add_argument("--list-tick", type=int, action="append", default=[])
    parser.add_argument("--tolerance", type=float, default=0.002, help="world units (and unit vector parts)")
    args = parser.parse_args()
    server_log = os.path.join(args.work, "server", "out.log")
    server = hashes(server_log)
    failed = False
    for client_log in sorted(glob.glob(os.path.join(args.work, "client-*", "out.log"))):
        name = os.path.basename(os.path.dirname(client_log))
        client = hashes(client_log)
        ticks = sorted(set(server) & set(client))
        same = [t for t in ticks if server[t] == client[t]]
        behind = collections.Counter()
        for t in ticks:
            if server[t] != client[t]:
                shift = [u - t for u in range(t - 15, t + 16) if server.get(u) == client[t]]
                behind[shift[0] if shift else "none"] += 1
        print("%s: %d hash ticks, %d the same; the rest by the server tick each matches (+n: the client at tick t shows the server at t + n): %s" %
              (name, len(ticks), len(same), dict(behind)))
        for tick in args.list_tick:
            a, b = props_list(server_log, tick), props_list(client_log, tick)
            if not a or not b:
                print("%s: tick %d: no list on %s" % (name, tick, "the server" if not a else "the client"))
                continue
            off, worst = [], 0.0
            for index in sorted(set(a) | set(b)):
                if index not in a or index not in b:
                    off.append("%d %s only on the %s" % (index, (a.get(index) or b.get(index))[0],
                                                          "client" if index not in a else "server"))
                    continue
                error = max(abs(x - y) for x, y in zip(a[index][1], b[index][1]))
                worst = max(worst, error)
                if error > args.tolerance:
                    off.append("%d %s off by %.4f" % (index, a[index][0], error))
            print("%s: tick %d: %d props on the server, %d on the client, worst %.4f%s" %
                  (name, tick, len(a), len(b), worst, "; " + ", ".join(off) if off else ""))
            failed = failed or bool(off)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
