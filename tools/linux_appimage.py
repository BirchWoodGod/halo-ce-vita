#!/usr/bin/env python3
"""Packs the 64-bit Linux build into an AppImage: one file that runs on its
own, made executable and started.

    python tools/linux_appimage.py [dist/chupathingyce-linux64-release]
        [--output dist/chupathingyce-linux64-release.AppImage] [--appimagetool path]

The build's folder (tools/ci_build.py linux64: the game, its SDL3 and the
files beside them, as the linux64 zip has them) goes into the AppImage's
usr/bin as it is, so the game finds what it finds beside itself in the zip.
Any library the game or SDL3 needs that is not one every desktop has goes
into usr/lib: what ldd finds, less KEEP_HOST (glibc, the graphics drivers'
libraries, X11, Wayland, sound, D-Bus and udev, which must be the system's
own). The portable build (--portable) needs none of these today, so usr/lib
is usually empty. Each library put there has its RUNPATH set to its own
folder with patchelf, since a RUNPATH only covers the file that has it, not
the libraries that file loads.

The AppImage mounts read-only, so the game keeps its settings, log and the
player's maps in the save root's usual place when it runs as one
(platform_app_folder, port/linux/src/port_config.c). It updates as one
file: the release's AppImage, chupathingyce-linux64-release.AppImage (signed
and in the release's updates.json like the zips), replaces it whole
(port/linux/src/updater.c). Its glibc is the build's:
tools/linux_glibc_check.py is run on it.

appimagetool (github.com/AppImage/appimagetool, the static type 2 runtime:
no libfuse2 needed to run the result) is taken from --appimagetool or
APPIMAGETOOL, else downloaded into build/appimage: a fixed release, checked
by its SHA-256, as is the runtime it is given. It runs extracted, so it
needs no FUSE either.
"""

import argparse
import hashlib
import os
import re
import shutil
import stat
import subprocess
import sys
import urllib.request
from pathlib import Path
from typing import Dict

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))

from tools import package_check, third_party_notices  # noqa: E402

WORK = ROOT / "build/appimage"
# (a release of each, and the file's SHA-256: the tool is run and the runtime
# is the start of every AppImage made, so neither is taken from a release
# that is rebuilt in place. To move to newer ones, change both lines of each)
APPIMAGETOOL_URL = "https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage"
APPIMAGETOOL_SHA256 = "ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0"
RUNTIME_URL = "https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64"
RUNTIME_SHA256 = "2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d"
# the icon, drawn from port/art/icon.svg (512 by 512)
ICON = ROOT / "port/android/art/android-icon.png"
NAME = "chupathingyce"

# the libraries that stay the system's: glibc, the GPU drivers' (OpenGL and
# Vulkan come with the driver), the display servers', sound's, D-Bus and
# udev
KEEP_HOST = re.compile(
    r"^(ld-linux|libc\.so|libm\.so|libdl\.so|libpthread|librt\.so|libgcc_s|libstdc\+\+|libGL|libEGL|"
    r"libGLX|libGLdispatch|libOpenGL|libvulkan|libdrm|libgbm|libX11|libXext\.|libXau|libXdmcp|libxcb|"
    r"libwayland|libdecor|libsystemd|libdbus|libudev|libasound|libpulse|libpipewire|libjack)"
)

APP_RUN = """#!/bin/sh
# The game, with the AppImage's own libraries found first. The caller's
# LD_LIBRARY_PATH is kept in CHUPATHINGYCE_HOST_LD_LIBRARY_PATH.
HERE="$(dirname "$(readlink -f "$0")")"
export CHUPATHINGYCE_HOST_LD_LIBRARY_PATH="${LD_LIBRARY_PATH:-}"
export LD_LIBRARY_PATH="$HERE/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
exec "$HERE/usr/bin/chupathingy" "$@"
"""

DESKTOP_ENTRY = f"""[Desktop Entry]
Type=Application
Name=Chupathingy
Comment=A port of the Halo: Combat Evolved decompilation
Exec=AppRun
Icon={NAME}
Categories=Game;ActionGame;
Terminal=false
"""


def libraries_needed(path: Path) -> Dict[str, Path]:
    """The shared libraries ldd finds for path, by name"""
    done = subprocess.run(["ldd", str(path)], capture_output=True, text=True)
    found = {}
    for line in done.stdout.splitlines():
        match = re.match(r"\s*(\S+)\s+=>\s+(\S+)", line)
        if match and Path(match.group(2)).is_file():
            found[match.group(1)] = Path(match.group(2))
    return found


def bundle_libraries(app: Path) -> int:
    """copies into usr/lib every library the game needs that is not
    KEEP_HOST's, until none is missing; how many"""
    library = app / "usr/lib"
    bundled = 0
    while True:
        files = [app / "usr/bin/chupathingy", *sorted((app / "usr/bin").glob("*.so*")), *sorted(library.glob("*.so*"))]
        missing = {}
        for file in files:
            for name, path in libraries_needed(file).items():
                if KEEP_HOST.match(name) or (app / "usr/bin" / name).exists() or (library / name).exists():
                    continue
                missing[name] = path
        if not missing:
            return bundled
        for name, path in sorted(missing.items()):
            print(f"bundled: {name} ({path})", flush=True)
            shutil.copy2(path.resolve(), library / name)
            bundled += 1


def sha256_of(path: Path) -> str:
    digest = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest()


def fetched(url: str, sha256: str, folder: Path) -> Path:
    """url's file in folder, downloaded once: only ever the file whose SHA-256
    is sha256 (one that is not is removed, and the build stops)"""
    target = folder / url.rsplit("/", 1)[1]
    if not target.is_file() or sha256_of(target) != sha256:
        print(f"downloading {url}", flush=True)
        part = target.with_name(target.name + ".part")
        with urllib.request.urlopen(url) as response, open(part, "wb") as f:
            shutil.copyfileobj(response, f)
        found = sha256_of(part)
        if found != sha256:
            part.unlink()
            sys.exit(f"{url} is not the file pinned: its SHA-256 is {found}, not {sha256}")
        part.replace(target)
    return target


def appimagetool(given: str) -> Path:
    if given:
        return Path(given)
    tool = fetched(APPIMAGETOOL_URL, APPIMAGETOOL_SHA256, WORK)
    tool.chmod(tool.stat().st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)
    return tool


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("build", nargs="?", type=Path, default=ROOT / "dist/chupathingyce-linux64-release")
    parser.add_argument("--output", type=Path, default=ROOT / f"dist/{NAME}-linux64-release.AppImage")
    parser.add_argument("--appimagetool", default=os.environ.get("APPIMAGETOOL", ""))
    args = parser.parse_args()
    if not (args.build / "chupathingy").is_file():
        print(f"error: no chupathingy in {args.build} (tools/ci_build.py linux64 release)", file=sys.stderr)
        return 1

    WORK.mkdir(parents=True, exist_ok=True)
    app = WORK / "AppDir"
    if app.exists():
        shutil.rmtree(app)
    (app / "usr/lib").mkdir(parents=True)
    # (not a halo stub an older build left beside the game: an AppImage is
    # started by its own file's name)
    shutil.copytree(args.build, app / "usr/bin", symlinks=True, ignore=shutil.ignore_patterns("halo"))
    # (the notices again, with the AppImage's own runtime, which appimagetool
    # puts at the start of the file: tools/third_party_notices.py)
    notices = app / "usr/bin" / third_party_notices.NAME
    if notices.is_file():
        features = third_party_notices.features_in(notices)
        third_party_notices.write(notices, "game", [*features, "appimage"])
    else:
        print(f"error: no {third_party_notices.NAME} in {args.build} (tools/ci_build.py linux64)", file=sys.stderr)
        return 1
    # (an artifact loses its executable bit)
    game = app / "usr/bin/chupathingy"
    game.chmod(game.stat().st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)

    if bundle_libraries(app):
        if not shutil.which("patchelf"):
            print("error: libraries to bundle, and no patchelf to set their RUNPATH", file=sys.stderr)
            return 1
        for library in sorted((app / "usr/lib").glob("*.so*")):
            subprocess.run(["patchelf", "--set-rpath", "$ORIGIN", str(library)], check=True)

    # (RecompLauncher's file at the AppDir's root, where the launcher reads an
    # AppImage's, #2464; tools/ci_build.py puts it in the zips)
    shutil.copy2(ROOT / "recomplauncher.json", app / "recomplauncher.json")
    (app / "AppRun").write_text(APP_RUN)
    (app / "AppRun").chmod(0o755)
    (app / f"{NAME}.desktop").write_text(DESKTOP_ENTRY)
    shutil.copy2(ICON, app / f"{NAME}.png")

    subprocess.run([sys.executable, str(ROOT / "tools/linux_glibc_check.py"), str(app)], check=True)
    # (nothing of a player's, config.toml or a log, which the AppImage would
    # carry to every player: #2029)
    found = package_check.check([app])
    for line in found:
        print(f"error: a player's own file in the AppImage: {line}", file=sys.stderr)
    if found:
        return 1

    args.output.parent.mkdir(parents=True, exist_ok=True)
    if args.output.exists():
        args.output.unlink()
    environment = dict(os.environ, ARCH="x86_64", APPIMAGE_EXTRACT_AND_RUN="1")
    # (the runtime given to the tool, which would otherwise download the
    # newest one itself)
    subprocess.run([str(appimagetool(args.appimagetool)), "--runtime-file",
                    str(fetched(RUNTIME_URL, RUNTIME_SHA256, WORK)), str(app), str(args.output)],
                   check=True, env=environment)
    print(f"{args.output.relative_to(ROOT) if args.output.is_relative_to(ROOT) else args.output}: "
          f"{args.output.stat().st_size / 1e6:.1f} MB", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
