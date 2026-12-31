#!/usr/bin/env python3
"""Checks that a kept level leaves the program as a made one would
(port/linux/game/halo2/h2_level_keep.c, h2_make_state.h).

A Halo 2 or Halo 3 dedicated server keeps each level it makes and puts it
back at the next load instead of making it again. The make also writes
module statics the game reads later: a level's water, its object physics
kinds, its soft ceiling walls. Each one is registered (H2_MAKE_STATE) and
kept with the level. A static that is not registered keeps the last made
level's values when a kept one is put back.

This runs a server three times on this machine, levels A, B, A each time:
once keeping levels (the second A is the kept one) and twice making every
level (HALO_LEVEL_KEEP=0). The server writes its own data and bss
(HALO_LEVEL_KEEP_AUDIT) before and after each make and after each level
load. The statics the second A's make wrote (the making run, before and
after its make) are the make's. In each run the second A's memory is
compared with the first A's, byte by byte: a byte the make writes that
changed in the keeping run - B's value left in it - and in neither making
run is the make's state a kept level did not bring back (nm names its
static). The check
fails and names it. What changes in a making run too - a clock, the network,
the bots' game, a heap address - is not counted.

A make that keeps a pointer to the heap in a static leaves another address
in each run: such a static is not plain data and is not kept; it is listed
apart (pointers) and allowed only in VOLATILE below, with why.

    python3 tools/level_keep_audit.py --server build/server-x64/chupathingyce-server \\
        --halo-maps ~/halo-maps/maps --maps ~/halo-maps/maps_halo3_mcc --set h3mcc --a guardian --b riverworld

    python3 tools/level_keep_audit.py --server build/server-x64/chupathingyce-server \\
        --halo-maps ~/halo-maps/maps --maps ~/halo-maps/maps_halo2_mcc/maps --set h2mcc --a lockout --b midship

--halo-maps is Halo 1's maps folder (the kit is made from its bloodgulch.map),
--maps the title's. Each run gets its own HOME, save, log and data folders
under --work. On Linux the server runs in its own network namespace
(unshare -rn) when it can: nothing listens beyond loopback, nothing reaches
the internet. Games start with nobody in them and one bot
(HALO_DEDICATED_TEST_EMPTY_GAMES). Needs nm (binutils). Stops its own
servers by their process IDs.
"""
import argparse
import bisect
import gzip
import os
import shutil
import signal
import subprocess
import sys
import tempfile
import time
from pathlib import Path

SETS = {
    "h2mcc": ("halo2", "mcc", "maps_halo2_mcc"),
    "h2xbox": ("halo2", "xbox", "maps_halo2_xbox"),
    "h3mcc": ("halo3", "mcc", "maps_halo3_mcc"),
    "h3x360": ("halo3", "xbox360", "maps_halo3_xbox360"),
}

# symbols that change with the time a run takes, whatever is kept: allowed
# to differ (each a prefix of the symbol's name)
# what a kept level may leave as it stands, and why. A kept level is a
# dedicated server's alone (h2_level_keep.c), and a server draws nothing:
# the make's drawing state stays the last made level's, and is never read.
# The rest are logs, counters and the C library's own.
DRAWING = (
    "halo_gl",                  # (pointers looked up late)
    "accelerations",            # particles' self accelerations (h2_particle_styles.c)
    "frame_level",              # the frame's look (h3_frame.c)
    "screen_effects",           # (h3_frame.c)
    "globals",                  # the objects' light probes (h3_object_light.c), the menus' characters (h3_menu_characters.c)
    "h3fx",                     # the effects' make: sheets, cache, the make's build (h3_effects.inc)
    "h3fx_emitter_refused",
    "h3o8_props",               # the props' colours (h3_obj8.inc)
    "dominants",                # the objects' light as last drawn, cleared by the make (h3_object_light.c)
    "dominant_first_person",
    "h3w_bitmaps",              # (h3_weapons.c: the HUD's)
    "native",                   # the bitmaps read as drawn (h3_level.c)
    "object_lightprobe",        # (a kept load lets it go: h3_level.c)
    "h3_water_coordinates",     # (as above)
    "h3_water_coordinates_side",
    "h3_water_coordinates_at",
    "h3_water_corner_count",    # (the coordinate map's make)
    "h3_water_corner_room",
    "h3_water_corners",
    "h3_water_vertex_count",
    "h3_water_light_at",
    "h3_water_light_count",
    "h2fx_target_write",        # (the effects' make, a function's own)
    "splash_function_text",
    "h2_lighting_bucket_cache",  # (h2_lighting.c: a memo of the light's buckets)
    "tails_pending",            # the textures' streaming (h2_texture_source.c)
    "tails_held_bytes",
)
LOGS = (
    "__malloc_context",         # the C library's heap
    "direct",                   # the virtual file's own (the record holds it: its ranges, its header)
    "h3m_buffer",               # the memory report's text
    "log_lines",
    "make_times",
    "reference_name_count",     # (the make's: a log's count)
    "repeats_baked_last",
    "level_read",               # (a function's own: the level's view, the make's)
    "h3w_object_shift",         # (a function's own: a map's answer, asked again for any other map)
    "debug_memory_globals",     # the memory's counters
    "h2_heap_in_use",
    "h2p_bytes",                # the make's own timings (h2_level.c)
    "h2p_calls",
    "h2p_phases",
    "h2p_spent",
    "h2p_io",
    "h2p_first",
    "h2p_last",
    "h2fx_emitter_refused",     # (a log's: once a run)
)
# the make's own work, let go or begun again by each make; the game reads
# what it wrote to the tags
MAKE_SCRATCH = (
    "h2v",                      # Halo 2's vehicles as made (h2_vehicles_dispose lets them go at the make's end)
    "h2w",                      # ... its weapons (h2_weapons_dispose)
    "h2fx_weather_tag_count",   # (h2_effects_write's)
    "level_gather",             # (a function's own: the make's gather)
    "emblem_stand_in_bitmap",   # (h2_bipeds_gather begins it again)
    "h2w_material_stand_ins",   # (a function's own, asked again for another map)
    "sky_background_light",     # (a function's own: the make's sky)
    "h2vd_definitions",         # the vehicles' damage: a kept load lets them go, read from the tags (h2_level_keep.c)
)
# the make's own open maps: pointers used within a make alone (each make
# sets its own before it reads them)
MAKE_HANDLES = (
    "h3c_falling_cache",        # (h3_characters.c)
    "h3v_level_cache",          # (h3_vehicles.c)
)
VOLATILE = DRAWING + LOGS + MAKE_HANDLES + MAKE_SCRATCH
# ... and such a pointer inside a registered struct: (symbol, offset, size)
VOLATILE_FIELDS = (
    ("h3w_dt", 0, 8),           # its cache (the table is read again for another map's: h3_weapons.c)
)


def volatile(name):
    """whether a symbol (nm's name: "globals.1.llvm.123", "level_read.level_view") is one of VOLATILE"""
    base = name.split(".llvm.")[0]
    return base in VOLATILE or base.split(".")[0] in VOLATILE


def run_server(args, work, name, keep):
    """One server: levels A, B, A, each loaded once. The audit folder"""
    menus, files, folder = SETS[args.set]
    root = work / name
    shutil.rmtree(root, ignore_errors=True)
    data, save, logs, home, audit = (root / "data", root / "save", root / "logs", root / "home", root / "audit")
    for d in (data / "admin" / "gametypes", data / "playlists", data / "halo2", save, logs, home, audit):
        d.mkdir(parents=True, exist_ok=True)
    (data / "maps").symlink_to(Path(args.halo_maps).resolve())
    (data / folder).symlink_to(Path(args.maps).resolve())
    if args.h2_fonts:
        (data / "halo2" / "h2_fonts").symlink_to(Path(args.h2_fonts).resolve())
    (data / "admin" / "gametypes" / "quick_slayer.toml").write_text('base = "slayer"\nname = "Quick"\ntime_limit = 1\n')
    (data / "playlists" / "pool.txt").write_text("".join(f"{m} quick_slayer\n" for m in (args.a, args.b, args.a, args.b)))
    env = {
        "PATH": "/usr/bin:/bin", "HOME": str(home), "HALO_DATA_ROOT": str(data), "HALO_SAVE_ROOT": str(save),
        "HALO_LOG_ROOT": str(logs), "HALO_CONFIG_PATH": str(save / "config.toml"),
        "HALO_NET_ADDRESS": "127.0.0.1", "HALO_NET_BROADCAST": "127.0.0.1", "HALO_NET_BROWSER": "http://127.0.0.1:9",
        "HALO_NET_STUN": "127.0.0.1:9", "HALO_NET_ONLINE": "false", "HALO_NET_ALLOW_UPNP": "false",
        "HALO_UPDATE_AUTO": "false", "HALO_DISCORD_APPLICATION": "", "HALO_CRASH_REPORTS": "no",
        "HALO_MOVE_OLD_MAP_FOLDERS": "no", "HALO_MAP_REPOSITORIES": "http://127.0.0.1:9", "HALO_NET_MAPS_URL": "",
        "HALO_DUMP_URL": "http://127.0.0.1:9", "HALO_NET_MAP_SHARE": "false", "HALO_PACK_MENUS": menus,
        "HALO_FILES_SET": files, "HALO_DEDICATED": "playlists/pool.txt", "HALO_DEDICATED_PUBLIC": "false",
        "HALO_NET_LIST_GAMES": "false", "HALO_DEDICATED_NAME": "Keep audit", "HALO_DEDICATED_POSTGAME_SECONDS": "3",
        "HALO_DEDICATED_CONSOLE": "false", "HALO_DEDICATED_TEST_EMPTY_GAMES": "1", "HALO_MPBOTS_COUNT": "1",
        "HALO_MPBOTS_DEDICATED": "true", "HALO_NET_REPORT_GAMES": "false", "HALO_NET_REPORT_HOSTED": "false",
        "HALO_NET_REPORT_EVENTS": "false", "HALO_VOLUME": "0", "HALO_LEVEL_KEEP_AUDIT": str(audit),
        "HALO_LEVEL_KEEP": "1" if keep else "0",
    }
    command = [str(Path(args.server).resolve())]
    if sys.platform.startswith("linux") and shutil.which("unshare") and not args.no_namespace:
        command = ["unshare", "-rn", "sh", "-c", 'ip link set lo up 2>/dev/null; exec "$0"', command[0]]
    else:
        # (no namespace of its own, as on macOS: ports of the run's own, away from another game's - the same for the
        # three runs, the level keep's settings counting it)
        env["HALO_TEST_PORT_BASE"] = str(41000 + (os.getpid() % 1800) * 10)
    out = open(root / "stdout.log", "wb")
    server = subprocess.Popen(command, cwd=data, env=env, stdout=out, stderr=subprocess.STDOUT, start_new_session=True)
    wanted = 3
    started = time.time()
    try:
        while time.time() - started < args.seconds:
            if server.poll() is not None:
                raise SystemExit(f"{name}: the server stopped (see {root / 'stdout.log'})")
            dumps = [p for p in audit.iterdir() if not p.name.startswith(".") and
                     not p.name.split(".bin")[0].endswith(("-ui", "-mainmenu")) and
                     "-pre-" not in p.name and "-post-" not in p.name]
            if len(dumps) >= wanted:
                time.sleep(2)
                break
            # (the menus' dumps are not compared: let go; the rest packed, 134 MB to a few)
            for p in sorted(audit.glob("*.bin"))[:-1]:
                if p.name.endswith(("-ui.bin", "-mainmenu.bin")):
                    p.unlink()
                else:
                    with open(p, "rb") as raw, gzip.open(str(p) + ".gz", "wb", compresslevel=1) as packed:
                        shutil.copyfileobj(raw, packed)
                    p.unlink()
            time.sleep(1)
        else:
            raise SystemExit(f"{name}: {wanted} level loads did not come in {args.seconds} s")
    finally:
        if server.poll() is None:
            os.killpg(server.pid, signal.SIGTERM)
            try:
                server.wait(20)
            except subprocess.TimeoutExpired:
                os.killpg(server.pid, signal.SIGKILL)
                server.wait()
        out.close()
    log = (logs / "debug.txt").read_text(errors="replace") if (logs / "debug.txt").exists() else ""
    return audit, log


def load(path):
    data = (gzip.open(path) if str(path).endswith(".gz") else open(path, "rb")).read()
    ranges, at = {}, 0
    while at < len(data):
        start = int.from_bytes(data[at:at + 8], "little")
        size = int.from_bytes(data[at + 8:at + 16], "little")
        ranges[start] = data[at + 16:at + 16 + size]
        at += 16 + size
    return ranges


def link_base(binary):
    """what a dump's offsets (from where the program's file is mapped) add to
    become nm's addresses: the first loaded segment's address less its file
    offset - 0 for a position-independent program. A macOS program's dump
    (h2_level_keep_audit) is at offsets from its __TEXT segment: that
    segment's address"""
    import struct
    with open(binary, "rb") as f:
        head = f.read(64)
        if head[:4] == b"\xcf\xfa\xed\xfe":
            ncmds, = struct.unpack_from("<I", head, 16)
            f.seek(32)
            for _ in range(ncmds):
                cmd, size = struct.unpack("<II", f.read(8))
                body = f.read(size - 8)
                if cmd == 0x19 and body[:16].rstrip(b"\0") == b"__TEXT":  # LC_SEGMENT_64
                    return struct.unpack_from("<Q", body, 16)[0]
            raise SystemExit(f"{binary}: no __TEXT segment")
        if head[:4] != b"\x7fELF" or head[4] != 2:
            raise SystemExit(f"{binary}: not a 64-bit ELF or Mach-O program")
        phoff, = struct.unpack_from("<Q", head, 32)
        phentsize, phnum = struct.unpack_from("<HH", head, 54)
        f.seek(phoff)
        table = f.read(phentsize * phnum)
    for k in range(phnum):
        kind, _, offset, vaddr = struct.unpack_from("<IIQQ", table, k * phentsize)
        if kind == 1:  # PT_LOAD
            return vaddr - offset
    return 0


def symbols(binary):
    """the program's data and bss symbols (start, size, name), at a dump's offsets.
    (Mach-O keeps no sizes: each symbol's runs to the next one's start, and
    its name loses the leading underscore)"""
    base = link_base(binary)
    out = subprocess.run(["nm", "-S", "--defined-only", binary], capture_output=True, text=True, check=True).stdout
    found = []
    macho = open(binary, "rb").read(4) == b"\xcf\xfa\xed\xfe"
    for line in out.splitlines():
        parts = line.split(None, 3)
        if len(parts) == 4 and parts[2].lower() in "bdgs":
            name = parts[3][1:] if macho and parts[3].startswith("_") else parts[3]
            found.append((int(parts[0], 16) - base, int(parts[1], 16), name))
    found.sort()
    if macho:
        found = [(start, (found[k + 1][0] - start) if k + 1 < len(found) else 1, name)
                 for k, (start, _, name) in enumerate(found)]
    return found


def changed_bytes(first, second):
    """the addresses whose bytes differ between two dumps of one run"""
    found = set()
    for start, a in first.items():
        b = second.get(start)
        if b is None:
            continue
        n = min(len(a), len(b))
        for block in range(0, n, 4096):
            if a[block:block + 4096] != b[block:block + 4096]:
                found.update(start + k for k in range(block, min(block + 4096, n)) if a[k] != b[k])
    return found


def owners(addresses, table):
    """the symbols those addresses are in"""
    starts = [s[0] for s in table]
    names = set()
    for address in addresses:
        q = bisect.bisect_right(starts, address) - 1
        if q >= 0 and table[q][0] <= address < table[q][0] + max(table[q][1], 1):
            names.add(table[q][2])
        else:
            names.add(f"(no symbol, offset {address & ~0xFF:#x}..)")
    return names


def dumps(audit, name):
    found = sorted(p for p in audit.iterdir() if p.name.split("-", 1)[1].split(".bin", 1)[0] == name)
    if len(found) < 2:
        raise SystemExit(f"{audit}: two loads of {name} were not written ({[p.name for p in found]})")
    return found[0], found[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--server", required=True, help="the dedicated server (or the game) to run")
    parser.add_argument("--halo-maps", required=True, help="Halo 1's maps folder (bloodgulch.map, for the kit)")
    parser.add_argument("--maps", required=True, help="the title's maps folder")
    parser.add_argument("--h2-fonts", help="Halo 2's fonts folder, if the set needs one")
    parser.add_argument("--set", choices=sorted(SETS), default="h3mcc")
    parser.add_argument("--a", default="guardian")
    parser.add_argument("--b", default="riverworld")
    parser.add_argument("--work", help="the runs' folder (a new one in the temporary folder if not given)")
    parser.add_argument("--seconds", type=int, default=900, help="the most one run waits for its loads")
    parser.add_argument("--no-namespace", action="store_true", help="no network namespace (loopback only either way)")
    parser.add_argument("--compare-only", action="store_true", help="compare the runs already in --work, run nothing")
    args = parser.parse_args()
    if not shutil.which("nm"):
        raise SystemExit("needs nm (binutils)")
    work = Path(args.work or tempfile.mkdtemp(prefix="level_keep_audit.")).resolve()
    work.mkdir(parents=True, exist_ok=True)

    if args.compare_only:
        kept_audit, made_audit, again_audit = (work / n / "audit" for n in ("keeping", "making", "making-again"))
    else:
        kept_audit, kept_log = run_server(args, work, "keeping", True)
        if f"level keep: {args.a}: the kept level used" not in kept_log:
            raise SystemExit(f"the keeping run did not use a kept {args.a} (see {work / 'keeping' / 'logs'})")
        made_audit, made_log = run_server(args, work, "making", False)
        if "level keep: off" not in made_log:
            raise SystemExit(f"the making run kept its levels (see {work / 'making' / 'logs'})")
        again_audit, _ = run_server(args, work, "making-again", False)

    table = symbols(args.server)
    made_files = sorted(made_audit.iterdir())
    pre = [p for p in made_files if p.name.split("-", 1)[1].startswith(f"pre-{args.a}.")]
    post = [p for p in made_files if p.name.split("-", 1)[1].startswith(f"post-{args.a}.")]
    if len(pre) < 2 or len(post) < 2:
        raise SystemExit(f"{made_audit}: the second {args.a}'s make was not written before and after")
    made_by_make = changed_bytes(load(pre[1]), load(post[1]))
    # (byte by byte, each run's second A against its first: a kept level that
    # leaves B's value where the make writes differs from its first make there;
    # a made one does not. A clock, the network, the bots, a heap address or
    # what a make leaves past its count change in every run)
    def second_against_first(audit):
        first, second = dumps(audit, args.a)
        return changed_bytes(load(first), load(second))

    kept_change = second_against_first(kept_audit)
    noise = second_against_first(made_audit) | second_against_first(again_audit)
    allowed = set()
    for name, offset, size in VOLATILE_FIELDS:
        for start, length, symbol in table:
            if symbol.split(".llvm.")[0] == name:
                allowed |= set(range(start + offset, start + offset + size))
    stale = sorted(s for s in owners((made_by_make & kept_change) - noise - allowed, table) if not volatile(s))
    print(f"{args.set} {args.a} after {args.b}: its make wrote {len(made_by_make)} bytes of statics; "
          f"{len(made_by_make & noise)} of them change in a making run too; {len(stale)} statics change after a kept load alone")
    if stale:
        print("the make's state a kept level did not bring back (register it: H2_MAKE_STATE, h2_make_state.h):")
        for name in stale:
            print("   ", name)
        return 1
    print("a kept level leaves the make's statics as a made one does")
    for name in ("keeping", "making", "making-again"):
        shutil.rmtree(work / name / "audit", ignore_errors=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
