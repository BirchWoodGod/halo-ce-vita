#!/usr/bin/env python3
"""vita_update_impact.py BEFORE AFTER [--rate KBS] [--strict]: what an engine change does to the Vita's compiled levels.

BEFORE and AFTER are two folders --make-vita-maps filled from the same maps, one by the engine before a change and one
by the engine after it (vitamaps/<title>/<level>/). For each level both have, each module's bytes and key are compared:

  Halo 3 (h3_level.c's "the made level's modules"): the BSP, the read's made bitmaps (records), the light (exposure
  note, lit blends, lightmaps), the tags (head, made header, tag bytes, ranges), the image's other ranges (the kit's,
  the sky's, the sandbox's maps the pack does not give), the pixel pack's plain bitmaps and its made maps and pieces,
  the bind;
  Halo 2 (h2_level.c's made level): the header's builder words, the tags, each BSP, the geometry kept apart, the rest.

and each file's transfer to a card holding BEFORE's files: the bytes a send carries (made_delta's chunks; the patch's
literal bytes before deflating, so an upper bound) and the time at KBS (1500: the Vita's FTP upload).

A module whose bytes changed while its key did not is a version not raised (h3_level.h's H3_LEVEL_*_VERSION, the Halo 2
builder's versions): a Vita with the files made before would take the old module. Listed as MISSING; --strict makes
the exit status 1. A module whose key changed while its bytes did not is listed as made again for nothing (the Vita
makes it at the next load until the PC's files are sent; nothing is sent for it).
Needs no game: it reads the files. The chunking is made_delta.c's, through a small harness built here (cc, zlib)."""
import hashlib
import os
import shutil
import struct
import subprocess
import sys
import zlib
from pathlib import Path

HALO2 = Path(__file__).resolve().parent.parent / "port" / "linux" / "game" / "halo2"
M = 1048576.0

HARNESS = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "made_delta.h"
void platform_log(const char *format, ...) { (void)format; }
int main(int argc, char **argv)
{
	/* (each pair: the bytes new in B's chunks against A's, A missing: all) */
	int k;
	made_delta_host_paths(1);
	for (k = 1; k + 1 < argc; k += 2)
	{
		struct made_delta_file a, b;
		int had = made_delta_file_chunks(argv[k], "a", &a);
		if (!made_delta_file_chunks(argv[k + 1], "b", &b))
			return 1;
		printf("%llu %llu %ld\n", had ? made_delta_literal_bytes(&a, &b) : b.size, b.size, b.chunk_count);
	}
	return 0;
}
"""


def harness(work):
    work.mkdir(parents=True, exist_ok=True)
    binary = work / "impact_delta"
    if binary.exists():
        return binary
    (work / "impact_delta.c").write_text(HARNESS)
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    subprocess.run([cc, "-O2", "-std=gnu11", "-w", "-I", str(HALO2), "-o", str(binary), str(work / "impact_delta.c"),
                    str(HALO2 / "made_delta.c"), "-lz"], check=True)
    return binary


def h(data):
    return hashlib.sha1(data).hexdigest()[:16]


def h3_modules(folder, level):
    image = (folder / f"{level}.h3level").read_bytes()
    head = image[:256]
    v = struct.unpack_from("<9I", head, 0)
    version, tag_bytes, nranges, ranges_at = v[1], v[3], v[4], v[8]
    bsp_off, bsp_size, _, lm_off, notes_at, note_count = struct.unpack_from("<6I", head, 112)
    rec_at, = struct.unpack_from("<Q", head, 136)
    rec_size, = struct.unpack_from("<Q", head, 148)
    keys = {}
    if version >= 4:
        count, = struct.unpack_from("<I", head, 168)
        names = ["bsp", "bitmaps", "light", "tags"]
        for k in range(count):
            m, ver, key = struct.unpack_from("<IIQ", head, 172 + 16 * k)
            keys[names[m]] = (ver, key)
    ranges = []
    for k in range(nranges):
        off, size, kind = struct.unpack_from("<3I", image, ranges_at + 24 * k)
        where, = struct.unpack_from("<Q", image, ranges_at + 24 * k + 12)
        ranges.append((off, size, kind, where))
    parts = {"bsp": [], "light": [], "bitmaps": [], "tags": [], "image other": []}
    parts["tags"].append(head[:168] + image[256:256 + 0x800 + tag_bytes] + image[ranges_at:ranges_at + 24 * nranges])
    parts["light"].append(image[notes_at:notes_at + 32 * note_count])
    parts["bitmaps"].append(image[rec_at:rec_at + rec_size])
    for off, size, kind, where in ranges:
        if kind != 0:
            continue
        data = image[where:where + size]
        if off == bsp_off:
            parts["bsp"].append(data)
        elif lm_off and lm_off <= off < lm_off + 8 * 1048576 and size == 1024 * 1024 * 2:
            parts["light"].append(data)
        else:
            parts["image other"].append(data)
    pack = (folder / f"{level}.h3pixels").read_bytes()
    f = struct.unpack_from("<8I", pack, len(pack) - 32)
    _, eb, ecount, eat, mb, mcount, mat, _ = f
    plain, made, memo_keys = [], [], []
    for n in range(ecount):
        o = eat + n * eb
        off, size = struct.unpack_from("<II", pack, o)
        plain.append(pack[o:o + eb] + pack[off:off + size])
    for n in range(mcount):
        o = mat + n * mb
        off, size = struct.unpack_from("<II", pack, o + 80)
        made.append(pack[o:o + mb] + pack[off:off + size])
        memo_keys.append(pack[o:o + 16])
    parts["pack: plain bitmaps"] = plain
    parts["pack: made maps and pieces"] = made
    bind = folder / f"{level}.h3bind"
    parts["bind"] = [bind.read_bytes()] if bind.exists() else []
    out = {}
    for name, pieces in parts.items():
        out[name] = (sum(len(p) for p in pieces), h(b"".join(h(p).encode() for p in pieces)), len(pieces),
                     {h(p) for p in pieces})
    # (the keys: the bind and the pack follow the tags' and the bitmaps')
    if keys:
        keys["image other"] = keys["tags"]
        keys["bind"] = keys["tags"]
        keys["pack: plain bitmaps"] = keys["bitmaps"]
    # (the pack's made maps and pieces: each its own key, a hash of its maker, sources and settings)
    keys["pack: made maps and pieces"] = h(b"".join(sorted(memo_keys)))
    return out, keys


def h2_modules(folder, level):
    raw = (folder / f"{level}.map").read_bytes()
    v = raw[:0x800] + zlib.decompress(raw[0x800:])
    u32 = lambda o: struct.unpack_from("<I", v, o)[0]
    off, size = u32(0x10), u32(0x14)
    t = v[off:off + size]
    first, scen_id, _, count = struct.unpack_from("<4I", t, 0)
    base = first - 0x24
    root = struct.unpack_from("<I", t, 0x24 + 32 * (scen_id & 0xFFFF) + 20)[0] - base
    bc, ba = struct.unpack_from("<II", t, root + 0x5A4)
    parts, spans = {}, []
    parts["header"] = v[:0x800]
    parts["tags"] = t
    spans.append((off, off + size))
    for k in range(bc):
        bo, bs = struct.unpack_from("<II", t, ba - base + 32 * k)
        parts[f"bsp {k}"] = v[bo:bo + bs]
        spans.append((bo, bo + bs))
    g = u32(0x72C)
    if g:
        _, _, _, mo, mbytes, _, _, cnt = struct.unpack_from("<8I", v, g)
        parts["geometry apart: models"] = v[mo:mo + mbytes]
        spans.append((mo, mo + mbytes))
        for k in range(cnt):
            e = struct.unpack_from("<5I", v, g + 32 + 20 * k)
            parts[f"geometry apart: bsp {k}"] = v[e[2]:e[2] + e[3]]
            spans.append((e[2], e[2] + e[3]))
    spans.sort()
    rest, at = [], 0x800
    for a, b in spans:
        if a > at:
            rest.append(v[at:a])
        at = max(at, b)
    rest.append(v[at:])
    parts["rest (bitmaps, lightmaps, sounds)"] = b"".join(rest)
    # (the keys: the header's builder words, the manifest's make version)
    words = {"builder": u32(0x704), "lighting": u32(0x710), "materials": u32(0x714), "effects": u32(0x718), "caps": u32(0x71C)}
    manifest = (folder / "manifest.txt").read_text(errors="replace")
    value = lambda name: ([line.split()[1] for line in manifest.splitlines() if line.startswith(name + " ")] or ["?"])[0]
    key = tuple(sorted(words.items())) + (("make", value("make_version")), ("format", value("format")),
                                          ("oldest", value("world_oldest")), ("oldest_xbox", value("world_oldest_xbox")))
    out = {name: (len(data), h(data), 1, {h(data)}) for name, data in parts.items()}
    return out, {name: key for name in parts}


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    rate = float(sys.argv[sys.argv.index("--rate") + 1]) if "--rate" in sys.argv else 1500.0
    strict = "--strict" in sys.argv
    before, after = Path(args[0]), Path(args[1])
    work = Path(os.environ.get("VITA_IMPACT_WORK", str(after / ".impact")))
    tool = harness(work)
    missing = 0
    total_full = total_sent = 0
    for title in ("halo3", "halo2"):
        top = after / "vitamaps" / title
        if not top.is_dir():
            continue
        for level in sorted(os.listdir(top)):
            a, b = before / "vitamaps" / title / level, top / level
            if not a.is_dir():
                continue
            fn = h3_modules if title == "halo3" else h2_modules
            ma, ka = fn(a, level)
            mb, kb = fn(b, level)
            print(f"== {title}/{level}")
            print(f"  {'module':34} {'MB':>7} {'bytes':>8} {'key':>8}  pieces changed")
            for name in mb:
                sa, ha, na, sa_set = ma.get(name, (0, "", 0, set()))
                sb, hb, nb, sb_set = mb[name]
                bytes_changed = ha != hb
                key_changed = (ka.get(name) != kb.get(name)) if ka and kb else None
                pieces = len(sb_set - sa_set)
                flag = ""
                if bytes_changed and key_changed is False:
                    flag = "  MISSING: its bytes changed, its key did not (raise its version)"
                    missing += 1
                elif not bytes_changed and key_changed:
                    flag = "  (key changed, same bytes: made again for nothing)"
                kc = "?" if key_changed is None else ("changed" if key_changed else "same")
                print(f"  {name:34} {sb / M:7.2f} {'changed' if bytes_changed else 'same':>8} {kc:>8}  {pieces} of {nb}{flag}")
            files = [f for f in sorted(os.listdir(b)) if not f.startswith(("make.", "delta.")) and (b / f).is_file()]
            pairs = []
            for f in files:
                pairs += [str(a / f), str(b / f)]
            res = subprocess.run([str(tool), *pairs], capture_output=True, text=True, check=True).stdout.split("\n")
            full = sent = 0
            for f, line in zip(files, res):
                lit, size, chunks = map(int, line.split())
                full += size
                sent += lit
            total_full += full
            total_sent += sent
            print(f"  transfer: today {full / M:.1f} MB ({2 * full / 1024 / rate:.0f} s with the read-back check), "
                  f"delta {sent / M:.2f} MB of new chunks before deflating ({sent / 1024 / rate:.1f} s at {rate:.0f} KB/s)")
    print(f"all levels: today {total_full / M:.1f} MB ({2 * total_full / 1024 / rate:.0f} s), delta {total_sent / M:.2f} MB "
          f"({total_sent / 1024 / rate:.1f} s); {missing} module(s) MISSING a version")
    return 1 if strict and missing else 0


if __name__ == "__main__":
    sys.exit(main())
