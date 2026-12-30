#!/usr/bin/env python3
"""A list of what the map loaders' shared pieces make of real maps, to keep
from one build of the code and hold against another (#1771's cleanup: the
pieces moved must give the same):

- each file's SHA-256 from every copy of it, which must all be Python's
  hashlib digest;
- each Ogg Vorbis stream in the files (Custom Edition, HaloMD, MCC and SPV3
  maps and their sounds.map), through ce_vorbis.c's decoders and resampler
  and mcc_vorbis.c's decoder: their samples' check values;
- each file's bytes (an Xbox map's inflated as the game reads it) as Xbox
  ADPCM blocks, through the desktop mixer's decoder and MCC's.

tools/content_hashes.c is the driver each piece is built into (with only that
piece's units; needs clang or cc). A tool, never part of a game build. Nothing is copied out of the maps but
into a scratch folder that is deleted (the Ogg streams, the inflated maps:
a few GB for the Xbox maps, in TMPDIR, so point that at a roomy disk).

    python3 tools/content_hashes.py --out before.txt ~/halo-maps/maps ~/halo-maps/maps_ce
    python3 tools/content_hashes.py --compare before.txt ~/halo-maps/maps ~/halo-maps/maps_ce
"""

import argparse
import hashlib
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DRIVER = ROOT / "tools" / "content_hashes.c"
SRC = ROOT / "port" / "linux" / "src"
GAME = ROOT / "port" / "linux" / "game"
# (the content module's units, port/common/content)
CONTENT = ROOT / "port" / "common" / "content" / "game"
MCC = ROOT / "port" / "common" / "mcc" / "game"
MONOCYPHER = ROOT / "port" / "third_party" / "monocypher"
STB = ROOT / "port" / "third_party" / "stb"

BATCH = 200

# ---------- the driver's builds (one per piece, with only that piece's units)

_FOLDER = None


def folder():
    global _FOLDER
    if _FOLDER is None:
        _FOLDER = Path(tempfile.mkdtemp(prefix="content_hashes_build_"))
    return _FOLDER


def compiler():
    for name in (os.environ.get("CC"), "clang", "cc", "gcc"):
        if name and shutil.which(name):
            return name
    raise SystemExit("content hashes: no C compiler (clang or cc)")


# (what p2p_crypto.c calls, declared ahead of it: the driver has them)
PRELUDE = "void posix_random_bytes(void *buffer, unsigned long size);\nvoid platform_log(const char *format, ...);\n"


def build(name, arguments, source=DRIVER):
    """the driver built with arguments (defines and units): its path"""
    (folder() / "prelude.h").write_text(PRELUDE)
    arguments = [str(folder() / "prelude.h") if word == "@PRELUDE@" else word for word in arguments]
    binary = folder() / name
    if not binary.exists():
        result = subprocess.run([compiler(), "-std=gnu11", "-O1", "-ffp-contract=off", "-o", str(binary), str(source),
                                 *arguments, "-lm", "-lpthread"], capture_output=True, text=True, cwd=ROOT)
        if result.returncode:
            raise SystemExit(f"{name} does not build:\n{result.stderr[-4000:]}")
    return binary


def run(binary, *arguments, env=None):
    result = subprocess.run([str(binary), *map(str, arguments)], capture_output=True, text=True, timeout=300,
                            env={**os.environ, **(env or {})})
    if result.returncode:
        raise SystemExit(f"{binary.name} failed:\n{result.stderr[-4000:]}")
    return result.stdout


CONTENT_SHA256 = CONTENT / "content_sha256.c"
SHA256_BUILDS = {
    "p2p": ["-DGOLDEN_SHA256_P2P", "-D__HALO_LINUX_PLATFORM_H", "-D__HALO_LINUX_POSIX_H", "-include", "@PRELUDE@", f"-I{SRC}",
            f"-I{MONOCYPHER}", str(SRC / "p2p_crypto.c"), str(MONOCYPHER / "monocypher.c"),
            str(MONOCYPHER / "monocypher-ed25519.c")],
    "identity": ["-DGOLDEN_SHA256_IDENTITY", "-iquote", str(ROOT / "port" / "linux" / "include"),
                 f"-I{MONOCYPHER}", str(SRC / "identity.c"), str(MONOCYPHER / "monocypher.c"),
                 str(MONOCYPHER / "monocypher-ed25519.c")],
    "playlist": ["-DGOLDEN_SHA256_PLAYLIST", f"-I{SRC}", f"-I{MONOCYPHER}", str(SRC / "playlist_manifest.c"),
                 str(MONOCYPHER / "monocypher.c"), str(MONOCYPHER / "monocypher-ed25519.c")],
    "update": ["-DGOLDEN_SHA256_UPDATE", f"-I{SRC}", str(SRC / "update_manifest.c")],
    "mcc": ["-DGOLDEN_SHA256_MCC", "-DHALO_MCC=1", f"-I{GAME}",
            *([str(GAME / "mcc_sha256.c")] if (GAME / "mcc_sha256.c").exists() else [])],
}
if CONTENT_SHA256.exists():
    for _units in SHA256_BUILDS.values():
        _units += [f"-I{GAME}", str(CONTENT_SHA256)]


def sha256_names():
    return list(SHA256_BUILDS)


VORBIS_BUILD = ["-DGOLDEN_VORBIS", "-DHALO_CUSTOM_EDITION", "-DHALO_MCC=1", f"-I{STB}", f"-I{GAME}",
                *(str(folder / name) for folder, name in ((GAME, "ce_vorbis.c"), (GAME, "mcc_vorbis.c"), (CONTENT, "content_vorbis.c"))
                  if (folder / name).exists())]

CONTENT_AUDIO = CONTENT / "content_audio.c"
ADPCM_EXPAND = "content_ima_expand" if CONTENT_AUDIO.exists() else "ima_expand"
ADPCM_UNITS = [f"-I{GAME}", str(CONTENT_AUDIO)] if CONTENT_AUDIO.exists() else []


def function(source, name):
    """a static function's text, by name"""
    match = re.search(r"^static [\w *]+\b" + name + r"\(", source, re.M)
    if not match:
        raise SystemExit(f"content hashes: function not found: {name}")
    start = source.index("{", match.start())
    depth, end = 1, start + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[match.start():end] + "\n"


def adpcm_code():
    """the mixer's decoder (from its tables to decode_adpcm) and MCC's IMA
    coder (from struct mcc_ima to mcc_ima_quantize), cut out of their files"""
    mixer = (SRC / "dsound_sdl.c").read_text()
    mcc = (MCC / "mcc_audio.c").read_text()
    code = ["#define XBOX_ADPCM_BLOCK_BYTES 36", "#define XBOX_ADPCM_BLOCK_SAMPLES 64",
            "#define CEILING(n, ceiling) ((n) > (ceiling) ? (ceiling) : (n))",
            "#define PIN(n, floor, ceiling) ((n) < (floor) ? (floor) : CEILING((n), (ceiling)))"]
    start = mixer.index("/* ---------- decoding")
    code.append(mixer[start:mixer.index("/* Xbox ADPCM: per block", start)])
    code.append(function(mixer, "decode_adpcm"))
    start = mcc.index("struct mcc_ima {")
    code.append(mcc[start:mcc.index("static int mcc_ima_advance", start)])
    code.append(function(mcc, "mcc_ima_advance"))
    if re.search(r"^static [\w *]+\bmcc_ima_quantize\(", mcc, re.M):
        code.append(function(mcc, "mcc_ima_quantize"))
    else:
        # (MCC's coder writes its blocks with content_audio.c's encoder now,
        # whose quantizer is the same one)
        code.append("static unsigned mcc_ima_quantize(struct mcc_ima *state, int sample)\n"
                    "{\n    return content_ima_quantize(sample, &state->value, &state->step);\n}\n")
    if CONTENT_AUDIO.exists():
        code.insert(0, '#include "content_audio.h"')
    return "\n".join(code)


def map_files(paths):
    files = []
    for path in map(Path, paths):
        if path.is_dir():
            files += sorted(p for p in path.rglob("*.map") if p.is_file())
        elif path.is_file():
            files.append(path)
    return files


def xbox_inflated(path, scratch):
    """an Xbox map as the game reads it (its tags inflated after its header),
    in scratch; other maps as they are"""
    data = path.read_bytes()
    if len(data) < 0x800 or data[:4] != b"daeh" or struct.unpack_from("<i", data, 4)[0] != 5:
        return path
    file_length = struct.unpack_from("<i", data, 8)[0]
    if len(data) == file_length:
        return path
    try:
        inflated = data[:0x800] + zlib.decompress(data[0x800:])
    except zlib.error:
        return path
    out = scratch / f"inflated-{hashlib.sha256(str(path).encode()).hexdigest()[:12]}.map"
    out.write_bytes(inflated)
    return out


def ogg_streams(data):
    """each whole Ogg stream in data, from its first page to its last: (offset,
    bytes)"""
    streams = []
    at = data.find(b"OggS")
    while at >= 0:
        start, serial, ok, end = at, None, False, at
        while data[end:end + 4] == b"OggS" and end + 27 <= len(data):
            flags = data[end + 5]
            segments = data[end + 26]
            if end + 27 + segments > len(data):
                break
            length = 27 + segments + sum(data[end + 27:end + 27 + segments])
            page_serial = data[end + 14:end + 18]
            if end == start:
                if not flags & 2:
                    break
                serial = page_serial
            elif page_serial != serial:
                break
            end += length
            if flags & 4:
                ok = True
                break
        if ok and end <= len(data):
            streams.append((start, data[start:end]))
            at = data.find(b"OggS", end)
        else:
            at = data.find(b"OggS", at + 4)
    return streams


def run_batches(binary, paths, env=None):
    lines = []
    for index in range(0, len(paths), BATCH):
        lines += run(binary, *paths[index:index + BATCH], env=env).splitlines()
    return lines


def content_hashes(paths, scratch):
    files = map_files(paths)
    names = {str(path): str(path) for path in files}
    lines = []
    # SHA-256: every copy, every file
    for name in sha256_names():
        builds = [({}, name)] + ([({"MCC_SHA256_PORTABLE": "1"}, "mcc-portable")] if name == "mcc" else [])
        for env, label in builds:
            binary = build(f"sha256_{name}", SHA256_BUILDS[name])
            for line in run_batches(binary, [str(path) for path in files], env=env):
                path, digest = line.rsplit(" ", 1)
                want = hashlib.sha256(Path(path).read_bytes()).hexdigest()
                if digest != want:
                    raise SystemExit(f"{label}: {path}: {digest}, not SHA-256's {want}")
    lines += [f"sha256 {path} {hashlib.sha256(path.read_bytes()).hexdigest()}" for path in files]
    # Ogg Vorbis streams
    oggs = []
    for path in files:
        for offset, stream in ogg_streams(path.read_bytes()):
            ogg = scratch / f"ogg-{len(oggs)}.ogg"
            ogg.write_bytes(stream)
            names[ogg.name] = f"{path}@{offset:x}"
            oggs.append(str(ogg))
    binary = build("vorbis", VORBIS_BUILD)
    for line in run_batches(binary, oggs, env={"GOLDEN_VORBIS_WHOLE": "1"}):
        name, rest = line.split(" ", 1)
        lines.append(f"vorbis {names[name]} {rest}")
    # Xbox ADPCM
    source = folder() / "content_hashes_adpcm.c"
    source.write_text(DRIVER.read_text().replace("@GOLDEN_ADPCM_CODE@", adpcm_code()))
    binary = build("adpcm", ["-DGOLDEN_ADPCM", f"-DGOLDEN_MIXER_EXPAND={ADPCM_EXPAND}",
                                    *ADPCM_UNITS], source)
    inflated = {str(xbox_inflated(path, scratch)): str(path) for path in files}
    for line in run_batches(binary, list(inflated)):
        path, rest = line.split(" ", 1)
        lines.append(f"adpcm {inflated[path]} {rest}")
    return lines, len(files), len(oggs)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("paths", nargs="+", help="map folders or files")
    parser.add_argument("--out", help="write the list here")
    parser.add_argument("--compare", help="a list written before: every line must be the same")
    args = parser.parse_args()
    scratch = Path(tempfile.mkdtemp(prefix="content_hashes_"))
    try:
        lines, file_count, ogg_count = content_hashes(args.paths, scratch)
    finally:
        shutil.rmtree(scratch, ignore_errors=True)
        if _FOLDER is not None:
            shutil.rmtree(_FOLDER, ignore_errors=True)
    print(f"content hashes: {file_count} files, {ogg_count} Ogg streams, {len(lines)} lines")
    if args.out:
        Path(args.out).write_text("\n".join(lines) + "\n")
    if args.compare:
        kept = Path(args.compare).read_text().splitlines()
        if kept != lines:
            differ = [f"- {a}\n+ {b}" for a, b in zip(kept, lines) if a != b]
            print("\n".join(differ[:40]) or f"{len(kept)} lines kept, {len(lines)} now")
            print("content hashes: DIFFERENT")
            return 1
        print("content hashes: the same")
    return 0


if __name__ == "__main__":
    sys.exit(main())
