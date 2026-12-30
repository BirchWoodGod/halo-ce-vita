#!/usr/bin/env python3
"""Builds the whole Vita app in one command: the three programs and the package.

    python3 tools/vita_package.py [--dev] [--build-number N] [--unsafe] [--preview] [--version-base TEXT] [--version-suffix TEXT]
                                  [--out DIR] [--jobs N]
                                  [--key KEY.pem [--channel stable|beta|nightly]]
                                  [-- more configure.py options]

From the repository's root, with the game in chupathingyce/ and VitaSDK in VITASDK (README.md, "Building it
yourself"). It runs, in turn:

1. `chupathingyce/configure.py --console-port port/vita --vita-all-games` with `--release` (not with --dev),
   `--vita-build-number N` and, with --unsafe, `--vita-unsafe` (an app that may write its own folder, which the
   updater needs: docs/vita-updater.md);
2. `ninja vita`: eboot.bin (Halo: Combat Evolved), build/vita/halo2/eboot.bin and build/vita/halo3/eboot.bin
   (Halo 2 and Halo 3, each with its own memory window), and build/vita/warthog.vpk with all three;
3. `tools/vita_vpk_check.py --package` on the VPK: every file listed, nothing in it but the build's own output,
   and its three programs the ones this build made;
4. with --out DIR: the VPK, its list of contents (contents.txt) and the build's description (package.json)
   copied there;
5. with --key KEY.pem (and --out): the update's files, their list and its signature in DIR/update, by
   `tools/vita_update_sign.py make --package`, and checked against the key.

The version, the build number and the title ID are given once, here, and are the same in the three programs,
param.sfo and the update's list. Nothing is published: a release is made by a person, from DIR.
"""

import argparse
import hashlib
import json
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def run(command, **kwargs):
    print("+ " + " ".join(str(part) for part in command), flush=True)
    return subprocess.run([str(part) for part in command], cwd=ROOT, check=True, **kwargs)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--dev", action="store_true", help="a dev build (WRTD00001, asserts on) instead of the release's")
    parser.add_argument("--build-number", type=int, default=1)
    parser.add_argument("--unsafe", action="store_true", help="the app may write its own folder (the updater's slots)")
    parser.add_argument("--preview", action="store_true",
                        help="the first public beta's switches (configure.py --vita-preview: port/vita/build.py PREVIEW)")
    parser.add_argument("--version-base", default="",
                        help="the version the Vita shows in place of the game's VERSION, \"0.9.3\" (--vita-version-base)")
    parser.add_argument("--version-suffix", default="",
                        help="after the version where the Vita shows it, \"-beta.1\" (--vita-version-suffix)")
    parser.add_argument("--out", type=Path, help="where the VPK and its lists are copied")
    parser.add_argument("--jobs", type=int, help="ninja's -j")
    parser.add_argument("--key", type=Path, help="the update's files too, signed with this key (with --out)")
    parser.add_argument("--channel", choices=("stable", "beta", "nightly"), default="stable")
    parser.add_argument("configure", nargs="*", help="after --: more options for configure.py")
    arguments = parser.parse_args()
    if arguments.key and not arguments.out:
        parser.error("--key needs --out")
    run([sys.executable, "chupathingyce/configure.py", "--console-port", "port/vita", "--vita-all-games",
         *([] if arguments.dev else ["--release"]), "--vita-build-number", arguments.build_number,
         *(["--vita-unsafe"] if arguments.unsafe else []), *(["--vita-preview"] if arguments.preview else []),
         *([f"--vita-version-base={arguments.version_base}"] if arguments.version_base else []),
         *([f"--vita-version-suffix={arguments.version_suffix}"] if arguments.version_suffix else []), *arguments.configure])
    run(["ninja", *(["-j", arguments.jobs] if arguments.jobs else []), "vita"])
    described = json.loads((ROOT / "build/vita/package.json").read_text(encoding="utf-8"))
    vpk = ROOT / described["vpk"]
    checked = run([sys.executable, "tools/vita_vpk_check.py", vpk, "--package", "build/vita/package.json"],
                  stdout=subprocess.PIPE, text=True).stdout
    print(checked, end="")
    data = vpk.read_bytes()
    summary = (f"{described['title']} {described['version']} ({described['app']}), APP_VER {described['app_version']}\n"
               f"{vpk.name}: {len(data)} bytes, md5 {hashlib.md5(data).hexdigest()}, "
               f"sha256 {hashlib.sha256(data).hexdigest()}\n")
    print(summary, end="")
    if arguments.out:
        out = arguments.out.resolve()
        out.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(vpk, out / vpk.name)
        shutil.copyfile(ROOT / "build/vita/package.json", out / "package.json")
        (out / "contents.txt").write_text(summary + "\n" + checked, encoding="utf-8")
        if arguments.key:
            run([sys.executable, "tools/vita_update_sign.py", "make", "--key", arguments.key.resolve(), "--out",
                 out / "update", "--package", "build/vita/package.json", "--channel", arguments.channel])
            public = run([sys.executable, "tools/vita_update_sign.py", "public", arguments.key.resolve()],
                         stdout=subprocess.PIPE, text=True).stdout
            public = [line.split(": ", 1)[1] for line in public.splitlines() if line.startswith("as hex")][0]
            run([sys.executable, "tools/vita_update_sign.py", "verify", "--public", public, out / "update"])
        print(f"in {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
