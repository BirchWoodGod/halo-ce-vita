#!/usr/bin/env python3
"""Lists what is in a built warthog.vpk and refuses one that holds anything but the build's own output.

    python3 tools/vita_vpk_check.py build/vita/warthog.vpk [--package build/vita/package.json]

A VPK is a zip file. It may hold only the program (eboot.bin), the two other games' programs by their names
(halo2.bin and halo3.bin: port/vita/build.py --vita-all-games), the system's description of the app
(sce_sys/param.sfo) and the files this repository keeps under port/vita/sce_sys and port/vita/app0, under the names
they have there. Anything else fails the check, and so does:

- a program that is not a homebrew program as VitaSDK makes one: a self-signed application for the Vita's processor
  with nothing in it encrypted (a module of Sony's is encrypted and is not an application), or one made with other
  rights than eboot.bin's;
- with --package (the build's own description, which configure.py writes): a program that is not, byte for byte, the
  one this build made;

- a name that is a game's data or a system module: a map, a made level, tags, bitmaps, sounds, a disc image, a movie,
  an Xbox program, a .suprx or .skprx (libshacccg.suprx above all: Sony's shader compiler is never shipped);
- a file that starts as one of those does, whatever it is called (a Halo map's "head", an Xbox program's "XBEH", a
  Bink movie, an Xbox 360 package, a signed module that is not one of the three programs);
- a program, or a VPK, larger than the build's own can be.

It prints every file with its size and SHA-256, so a build's log says exactly what a player would install. The build
needs no game files and embeds none (the menus' files, the HUD's sheets and the fonts are the game repository's own:
tools/vita_embed_assets.py, tools/vita_embed_fonts.py, tools/vita_setup_fonts.py); this is the check that it stays so.

    python3 tools/vita_vpk_check.py --self-test     # the check refuses what it should
"""

import fnmatch
import hashlib
import io
import json
import struct
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PORT = ROOT / "port" / "vita"
# (a program with everything built in is 15 to 20 MB, the shader programs 1 MB)
MOST_PROGRAM_BYTES = 32 * 1024 * 1024
MOST_BYTES = 96 * 1024 * 1024
# the programs a VPK may hold, by name: the app's own, and the other two games'
PROGRAM = "eboot.bin"
PROGRAMS = (PROGRAM, "halo2.bin", "halo3.bin")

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
# a homebrew program's two kinds of rights (vita-make-fself: with -s, "safe", and without)
HOMEBREW_AUTHORITIES = (0x2F00000000000001, 0x2F00000000000002)


def program_read(data):
    """a signed Vita program's header: (authority, problems). VitaSDK's vita-make-fself writes a self-signed
    application: the SCE header, the application's description, the ELF header of an ARM program in plain, and a
    line a segment that says it is not encrypted"""
    found = []
    try:
        magic, _, _, kind = struct.unpack_from("<4sIHH", data, 0)
        self_size, = struct.unpack_from("<Q", data, 0x20)
        application, elf, _, _, segments = struct.unpack_from("<5Q", data, 0x38)
        authority, _, self_type = struct.unpack_from("<QII", data, application)
        elf_magic, = struct.unpack_from("<4s", data, elf)
        elf_type, machine = struct.unpack_from("<HH", data, elf + 16)
        count, = struct.unpack_from("<H", data, elf + 44)
        encrypted = [struct.unpack_from("<4Q", data, segments + index * 32)[3] != 2 for index in range(count)]
    except struct.error:
        return None, ["not a whole signed Vita program"]
    if magic != SIGNED_MODULE or kind != 1 or self_size != len(data):
        found.append("not a whole signed Vita program")
    if self_type != 8 or authority not in HOMEBREW_AUTHORITIES:
        found.append("not a homebrew application (another kind of signed module)")
    if elf_magic != b"\x7fELF" or machine != 40 or elf_type != 0xFE04 or not count:
        found.append("not a program for the Vita's processor as VitaSDK links one")
    if any(encrypted):
        found.append("it has an encrypted part: not a program this build made")
    return authority, found


def allowed_names():
    """the names a VPK may hold: the programs, the app's description, and the repository's own files for it"""
    names = {*PROGRAMS, "sce_sys/param.sfo"}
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
    if data.startswith(SIGNED_MODULE) and name not in PROGRAMS:
        found.append("a signed module that is not one of the programs")
    if name in PROGRAMS:
        found += program_read(data)[1]
        if len(data) > MOST_PROGRAM_BYTES:
            found.append(f"larger than a program can be ({MOST_PROGRAM_BYTES})")
    return found


def check(archive, allowed, out=sys.stdout, built=None):
    """prints the VPK's files; returns the reasons it is refused (none: it holds only the build's output).
    built: the SHA-256 of each program as the build made it (--package), which the VPK's must then be"""
    refused = []
    total = 0
    authorities = {}
    with zipfile.ZipFile(archive) as vpk:
        entries = [entry for entry in vpk.infolist() if not entry.is_dir()]
        print(f"{'bytes':>10}  {'sha256':<64}  name", file=out)
        for entry in sorted(entries, key=lambda entry: entry.filename):
            data = vpk.read(entry)
            total += len(data)
            print(f"{len(data):>10}  {hashlib.sha256(data).hexdigest()}  {entry.filename}", file=out)
            for problem in problems(entry.filename, data, allowed):
                refused.append(f"{entry.filename}: {problem}")
            if entry.filename in PROGRAMS:
                authorities[entry.filename] = program_read(data)[0]
                if built is not None and built.get(entry.filename) != hashlib.sha256(data).hexdigest():
                    refused.append(f"{entry.filename}: not the program this build made")
        names = {entry.filename for entry in entries}
    print(f"{total:>10}  in {len(entries)} files", file=out)
    for needed in (PROGRAM, "sce_sys/param.sfo"):
        if needed not in names:
            refused.append(f"{needed}: missing")
    for name, authority in authorities.items():
        if authority != authorities.get(PROGRAM):
            refused.append(f"{name}: made with other rights than {PROGRAM}'s")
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

    def program(authority=HOMEBREW_AUTHORITIES[1], self_type=8, machine=40, encrypted=2, more=b""):
        """a stand-in for vita-make-fself's output: the header's fields this check reads, and some bytes"""
        data = bytearray(0x200) + b"program" + more
        struct.pack_into("<4sIHH", data, 0, SIGNED_MODULE, 3, 0xC0, 1)
        struct.pack_into("<Q", data, 0x20, len(data))
        struct.pack_into("<5Q", data, 0x38, 0x80, 0xA0, 0xE0, 0, 0x140)
        struct.pack_into("<QII", data, 0x80, authority, 0, self_type)
        struct.pack_into("<4s", data, 0xA0, b"\x7fELF")
        struct.pack_into("<HH", data, 0xA0 + 16, 0xFE04, machine)
        struct.pack_into("<H", data, 0xA0 + 44, 1)
        struct.pack_into("<4Q", data, 0x140, 0x200, 7, 2, encrypted)
        return bytes(data)

    good = {"eboot.bin": program(), "sce_sys/param.sfo": b"\x00PSF", "shaders.pak": b"pack",
            "sce_sys/icon0.png": b"\x89PNG"}
    three = {**good, "halo2.bin": program(more=b"2"), "halo3.bin": program(more=b"3")}
    allowed = set(three)
    quiet = io.StringIO()
    assert check(vpk(good), allowed, quiet) == []
    assert check(vpk(three), allowed, quiet) == []
    sums = {name: hashlib.sha256(three[name]).hexdigest() for name in PROGRAMS}
    assert check(vpk(three), allowed, quiet, sums) == []
    assert check(vpk(three), allowed, quiet, {**sums, "halo3.bin": sums["halo2.bin"]}), "another build's program"
    assert check(vpk({**three, "halo4.bin": program()}), allowed | {"halo4.bin"}, quiet), "a fourth program"
    cases = {
        "a map": {"maps/bloodgulch.map": b"daeh"},
        "a map by another name": {"sce_sys/icon1.png": b"daeh" + b"\x00" * 64},
        "a big-endian map": {"guardian.bin": b"head"},
        "a made level": {"vitamaps/halo3/guardian/guardian.h3pixels": b"x"},
        "the shader compiler": {"sce_sys/libshacccg.suprx": SIGNED_MODULE + b"x"},
        "a module by another name": {"data.bin": SIGNED_MODULE + b"x"},
        "a module under a program's name": {"halo2.bin": SIGNED_MODULE + b"x"},
        "a system module under a program's name": {"halo2.bin": program(self_type=6)},
        "another authority's program": {"halo3.bin": program(authority=0x2800000000000001)},
        "an encrypted program": {"halo3.bin": program(encrypted=1)},
        "a program for another processor": {"halo2.bin": program(machine=20)},
        "a program with other rights than eboot.bin's": {"halo2.bin": program(authority=HOMEBREW_AUTHORITIES[0])},
        "a game's program under a program's name": {"halo2.bin": b"XBEH" + b"\x00" * 64},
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
    built = None
    if len(sys.argv) == 4 and sys.argv[2] == "--package":
        # (the build's own files, from where it was configured: the folder build/ is in)
        described = json.loads(Path(sys.argv[3]).read_text(encoding="utf-8"))
        root = Path(sys.argv[3]).resolve().parent
        while root != root.parent and not (root / described["files"][PROGRAM]).is_file():
            root = root.parent
        built = {name: hashlib.sha256((root / path).read_bytes()).hexdigest()
                 for name, path in described["files"].items() if name in PROGRAMS}
    elif len(sys.argv) != 2:
        sys.exit("usage: vita_vpk_check.py warthog.vpk [--package build/vita/package.json] | --self-test")
    refused = check(sys.argv[1], allowed_names(), built=built)
    if refused:
        print("\nREFUSED: this VPK holds more than the build's own output:")
        for line in refused:
            print("  " + line)
        return 1
    print("\nok: only the app's programs, its description and the repository's own files for it" +
          ("; the programs are this build's" if built is not None else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main())
