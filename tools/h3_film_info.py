#!/usr/bin/env python3
"""h3_film_info.py FILM [--env]: a Halo 3 film's chunks, setup and records (port/linux/game/halo2/h3_film.c's
format, a campaign film's in port/linux/game/halo3/h3_film_campaign.inc), its size a minute; with --env the map and whether the host watched, for playing it back."""
import struct
import sys


def chunks(data):
    at = 0
    while at + 12 <= len(data):
        kind = data[at:at + 4].decode("latin1")
        size, major, minor = struct.unpack_from("<IHH", data, at + 4)
        if size < 12 or at + size > len(data):
            break
        yield kind, at, size, major, minor
        if kind == "_eof":
            break
        at += size


def setup(body):
    fields = struct.unpack_from("<12i", body, 0)
    names = ["version", "title", "action_size", "network_game_size", "network_player_size", "start_tick",
             "options_seed", "network_seed", "rules", "host_spectates", "local_machine_index", "check_ticks"]
    out = dict(zip(names, fields))
    out["options_seed"] &= 0xFFFFFFFF
    out["network_seed"] &= 0xFFFFFFFF
    out["map_name"] = body[48:48 + 256].split(b"\0")[0].decode("latin1")
    out["files"] = body[304:320].split(b"\0")[0].decode("latin1")
    out["has_network_game"] = struct.unpack_from("<i", body, 320)[0]
    return out


def stream(data, start, end):
    counts = {}
    ticks = 0
    words = 0
    at = start
    last_check = None
    passes = []
    while at < end:
        kind = chr(data[at])
        counts[kind] = counts.get(kind, 0) + 1
        at += 1
        if kind == "T":
            flags = data[at]
            at += 1
            ticks += 1
            while data[at] != 0xFF:
                mask = data[at + 1]
                n = bin(mask).count("1")
                words += n
                at += 2 + 4 * n
            at += 1
        elif kind == "P":
            at += 3 + 32 + 80
        elif kind == "G":
            at += 1
        elif kind == "S":
            at += 12
        elif kind in "RDd":
            at += 2 + struct.unpack_from("<H", data, at)[0]
        elif kind == "C":
            last_check = struct.unpack_from("<iQ", data, at)
            at += 20
        elif kind == "M":
            # (a campaign film: a pass of the main loop's start - requests, structure BSP, the tick after it)
            requests, bsp, after = struct.unpack_from("<IhI", data, at)
            passes.append((ticks, requests, bsp, after))
            at += 10
        elif kind in "sK":
            pass
        elif kind == "E":
            at += 1
            break
        else:
            raise SystemExit(f"bad record {kind!r} at {at - 1}")
    return counts, ticks, words, last_check, passes


def main():
    path = sys.argv[1]
    data = open(path, "rb").read()
    info = {}
    for kind, at, size, major, minor in chunks(data):
        info[kind] = (at, size, major, minor)
    s = setup(data[info["cfst"][0] + 12:]) if "cfst" in info else {}
    if "--env" in sys.argv:
        base = s["map_name"].replace("\\", "/").split("/")[-1]
        print(f"MAP={base} SPECTATES={'true' if s['host_spectates'] else 'false'}")
        return
    at, size, _, _ = info["flmd"]
    counts, ticks, words, last_check, passes = stream(data, at + 12, at + size)
    head = info["flmh"][0]
    length = struct.unpack_from("<i", data, head + 0xF92C)[0]
    stream_bytes = size - 12
    minutes = ticks / 1800.0 if ticks else 0
    print(f"{path}: {len(data)} bytes, chunks " + " ".join(f"{k}:{v[1]:#x}/v{v[2]}.{v[3]}" for k, v in info.items()))
    print(f"  setup: {s}")
    print(f"  flmh length {length} ticks; stream {stream_bytes} bytes, {ticks} ticks ({minutes:.2f} min), records {counts}, "
          f"changed words {words}, last check {last_check}")
    if "cfcg" in info:
        fields = struct.unpack_from("<6i", data, info["cfcg"][0] + 12)
        print("  campaign: " + ", ".join(f"{n} {v}" for n, v in zip(
            ["version", "campaign", "difficulty", "firefight", "players", "structure_bsp"], fields)))
        names = ["bsp-switch", "lost", "won", "respawn", "save", "map-change", "revert", "skip-cinematic"]
        acted = {}
        for index, (tick, requests, bsp, after) in enumerate(passes):
            what = "+".join(n for b, n in enumerate(names) if requests >> b & 1) or hex(requests)
            if requests & 1:
                what += f"({bsp})"
            acted[what] = acted.get(what, 0) + 1
            # (a pass that moved the game's clock back: a revert to the save)
            if index and after < passes[index - 1][3]:
                what += f" back to tick {after}"
                acted[what] = acted.get(what, 0) + 1
        print(f"  main loop passes: {acted}")
    if minutes:
        print(f"  {stream_bytes / 1024 / minutes:.1f} KB a minute of stream, {len(data) / 1024 / minutes:.1f} KB a minute of file")


main()
