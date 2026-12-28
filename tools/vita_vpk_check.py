#!/usr/bin/env python3
"""Lists what is in a built warthog.vpk and refuses one that holds anything but the build's own output.

    python3 tools/vita_vpk_check.py build/vita/warthog.vpk

A VPK is a zip file. It may hold only the program (eboot.bin), the system's description of the app (sce_sys/param.sfo)
and the files this repository keeps under port/vita/sce_sys and port/vita/app0, under the names they have there.
Anything else fails the check, and so does:

- a name that is a game's data or a system module: a map, a made level, tags, bitmaps, sounds, a disc image, a movie,
  an Xbox program, a .suprx or .skprx (libshacccg.suprx above all: Sony's shader compiler is never shipped);
- a file that starts as one of those does, whatever it is called (a Halo map's "head", an Xbox program's "XBEH", a
  Bink movie, an Xbox 360 package, a signed module that is not eboot.bin);
- a VPK larger than the program and its few files can be.

It prints every file with its size and SHA-256, so a build's log says exactly what a player would install. The build
needs no game files and embeds none (the menus' files, the HUD's sheets and the fonts are the game repository's own:
tools/vita_embed_assets.py, tools/vita_embed_fonts.py, tools/vita_setup_fonts.py); this is the check that it stays so.

    python3 tools/vita_vpk_check.py --self-test     # the check refuses what it should
"""

import fnmatch
import hashlib
import io
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PORT = ROOT / "port" / "vita"
# (the program with everything built in is about 15 MB, the shader programs 1 MB)
MOST_BYTES = 64 * 1024 * 1024

# names no build output has (lower case; the whole path, or its last part)
REFUSED_NAMES = (
    "*.map", "*.h3pixels", "*.h3level", "*.h3bind", "*.h2level", "delta.idx*", "*.dpatch", "*.dnew",
    "*.iso", "*.xiso", "*.xbe", "*.xex", "*.bik", "*.bk2", "*.wmv", "*.wma", "*.xwb", "*.xsb", "*.fsb", "*.fmod",
    "*.wav", "*.ogg", "*.mp3", "*.adpcm", "*.tag", "*.tags", "*.bitmap", "*.bitmaps", "*.sound", "*.sounds",
    "*.dds", "*.xpr", "*.pak2", "*.module", "*.dat", "*.suprx", "*.skprx", "*.self", "*.pkg", "*.rif",
    "maps/*", "*/maps/*", "tags/*", "*/tags/*", "bitmaps/*", "*/bitmaps/*", "sound/*", "*/sound/*", "sounds/*",
    "*/sounds/*", "vitamaps/*", "*/vitamaps/*", "saves/*", "*/saves/*", "*shacccg*",
)

# how a file of a game's, or a system module, starts
REFUSED_STARTS = (
    (b"daeh", "a Halo map (little-endian header)"),
    (b"head", "a Halo map (big-endian header)"),
    (b"XBEH", "an Xbox program"),
    (b"XEX2", "an Xbox 360 program"),
    (b"BIK", "a Bink movie"),
    (b"KB2", "a Bink 2 movie"),
    (b"LIVE", "an Xbox 360 package"),
    (b"CON ", "an Xbox 360 package"),
    (b"PIRS", "an Xbox 360 package"),
    (b"XDVDFS", "an Xbox disc image"),
    (b"RIFF", "a RIFF file (a sound)"),
    (b"OggS", "an Ogg file (a sound)"),
    (b"FSB", "an FMOD sound bank"),
    (b"\x7fPKG", "a PlayStation package"),
)
SIGNED_MODULE = b"SCE\x00"


def allowed_names():
    """the names a VPK may hold: the program, its description, and the repository's own files for it"""
    names = {"eboot.bin", "sce_sys/param.sfo"}
    for folder, prefix in ((PORT / "sce_sys", "sce_sys/"), (PORT / "app0", "")):
        for path in sorted(folder.rglob("*")) if folder.is_dir() else []:
            if path.is_file():
                names.add(prefix + path.relative_to(folder).as_posix())
    return names


def problems(name, data, allowed):
    found = []
    lower = name.lower()
    if name not in allowed:
        found.append("not one of the build's files")
    for pattern in REFUSED_NAMES:
        if fnmatch.fnmatch(lower, pattern) or fnmatch.fnmatch(lower.rsplit("/", 1)[-1], pattern):
            found.append(f"its name is a game's data or a system module ({pattern})")
            break
    for start, what in REFUSED_STARTS:
        if data.startswith(start):
            found.append(f"it starts as {what} does")
    if data.startswith(SIGNED_MODULE) and name != "eboot.bin":
        found.append("a signed module that is not the program")
    if name == "eboot.bin" and not data.startswith(SIGNED_MODULE):
        found.append("the program is not a signed Vita program")
    return found


def check(archive, allowed, out=sys.stdout):
    """prints the VPK's files; returns the reasons it is refused (none: it holds only the build's output)"""
    refused = []
    total = 0
    with zipfile.ZipFile(archive) as vpk:
        entries = [entry for entry in vpk.infolist() if not entry.is_dir()]
        print(f"{'bytes':>10}  {'sha256':<64}  name", file=out)
        for entry in sorted(entries, key=lambda entry: entry.filename):
            data = vpk.read(entry)
            total += len(data)
            print(f"{len(data):>10}  {hashlib.sha256(data).hexdigest()}  {entry.filename}", file=out)
            for problem in problems(entry.filename, data, allowed):
                refused.append(f"{entry.filename}: {problem}")
        names = {entry.filename for entry in entries}
    print(f"{total:>10}  in {len(entries)} files", file=out)
    for needed in ("eboot.bin", "sce_sys/param.sfo"):
        if needed not in names:
            refused.append(f"{needed}: missing")
    if total > MOST_BYTES:
        refused.append(f"{total} bytes unpacked: more than the program and its files can be ({MOST_BYTES})")
    return refused


def self_test():
    def vpk(files):
        buffer = io.BytesIO()
        with zipfile.ZipFile(buffer, "w") as archive:
            for name, data in files.items():
                archive.writestr(name, data)
        buffer.seek(0)
        return buffer

    good = {"eboot.bin": SIGNED_MODULE + b"program", "sce_sys/param.sfo": b"\x00PSF", "shaders.pak": b"pack",
            "sce_sys/icon0.png": b"\x89PNG"}
    allowed = set(good)
    quiet = io.StringIO()
    assert check(vpk(good), allowed, quiet) == []
    cases = {
        "a map": {"maps/bloodgulch.map": b"daeh"},
        "a map by another name": {"sce_sys/icon1.png": b"daeh" + b"\x00" * 64},
        "a big-endian map": {"guardian.bin": b"head"},
        "a made level": {"vitamaps/halo3/guardian/guardian.h3pixels": b"x"},
        "the shader compiler": {"sce_sys/libshacccg.suprx": SIGNED_MODULE + b"x"},
        "a module by another name": {"data.bin": SIGNED_MODULE + b"x"},
        "sounds": {"sounds/a.bin": b"x"},
        "a sound": {"music.wav": b"RIFF"},
        "a movie": {"intro.bik": b"BIKi"},
        "an unlisted file": {"readme.txt": b"hello"},
    }
    for what, more in cases.items():
        assert check(vpk({**good, **more}), allowed, quiet), what
    assert check(vpk({name: data for name, data in good.items() if name != "eboot.bin"}), allowed, quiet)
    assert check(vpk({**good, "eboot.bin": b"\x7fELF"}), allowed, quiet)
    print("vita_vpk_check: the self test passed")
    return 0


def main():
    if sys.argv[1:] == ["--self-test"]:
        return self_test()
    if len(sys.argv) != 2:
        sys.exit("usage: vita_vpk_check.py warthog.vpk | --self-test")
    refused = check(sys.argv[1], allowed_names())
    if refused:
        print("\nREFUSED: this VPK holds more than the build's own output:")
        for line in refused:
            print("  " + line)
        return 1
    print("\nok: only the program, its description and the repository's own files for it")
    return 0


if __name__ == "__main__":
    sys.exit(main())
