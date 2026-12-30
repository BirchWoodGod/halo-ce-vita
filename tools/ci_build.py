#!/usr/bin/env python3
"""Builds one native port in one configuration, as the GitHub workflow does
(.github/workflows/build.yml), and collects what it built into dist/:

    python tools/ci_build.py linux debug
    python tools/ci_build.py android64 release
    python tools/ci_build.py server-x64 release --alpine
    python tools/ci_build.py freebsd64 release      (on FreeBSD)
    python tools/ci_build.py steamdeck release      (the Steam Deck's own build)

Builds are portable (any x86-64 processor; for the arm64 server, any
64-bit ARM), so they run on other computers. Debug builds skip link-time
and profile-guided optimisation, which only make the build slower; release
builds use both, as a local release build does (profile-guided
optimisation needs clang 22 or later, and is skipped with an older one). CI_COMPILER_LAUNCHER (ccache, say) is
passed on as --compiler-launcher.

The version comes from the environment (tools/version.py), which
ChupathingyCE's release workflows set: HALO_VERSION (0.5.0b, or
0.5.0b-nightly.42), and HALO_RELEASE_BUILD=1 for a release (whose version
must be VERSION's). Without them, a build is VERSION's -dev and never looks
for updates.

The Android app is signed with ChupathingyCE's key when
port/android/keystore.properties is there (the release workflows write it;
port/android/README.md): chupathingyce-android64-<config>.apk. Without it
(pull requests, forks), the debug build has the runner's own key,
chupathingyce-android64-debug-testkey.apk, which installs over nothing
signed with ChupathingyCE's key, and the release build is unsigned,
chupathingyce-android64-release-unsigned.apk.

The Steam Deck's build (steamdeck) is ninja linux64 configured with
--steam-deck (docs/steamdeck.md): Zen 2 code, the Deck's defaults, and no
updates of its own. It goes into dist/chupathingyce-steamdeck-<config>
with the Linux build's files and the Deck's launcher, chupathingy-deck.sh
(port/linux/steamdeck), which Steam's "Add a Non-Steam Game" starts. It is a
test build, published from 0.9.3a as Chupathingy-<version>-SteamDeck.zip
while the command repository's manifest says so.

The dedicated server (server-x86, server-x64, server-arm64:
tools/server_build.py) is built against musl, so that it is one static
program: on a musl system (Alpine Linux) as it is, or with --alpine in
Alpine's Docker container of the server's architecture (an x86 one runs on
an x86-64 machine, an arm64 one on an arm64 machine); it goes into
dist/chupathingyce-server-linux-<arch> (-debug for a debug build), with
its README and playlists. A release's server there is stripped of its debug
information; a debug build's keeps it. The Windows server
(server-windows64: tools/windows_build.py, on Windows) goes into
dist/chupathingyce-server-windows-x64, with start-server.bat and its README
(server/windows); its symbols are its PDB, apart.
"""

import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))

from tools import package_check, third_party_notices  # noqa: E402
from tools.version import base_version, commit, release_build, version  # noqa: E402

# what each port's build leaves, and what goes into dist/
OUTPUTS = {
    # (and the SDL3 each portable build brings, tools/linux_build.py, its
    # license in THIRD-PARTY-NOTICES.txt with the others'). The game is
    # chupathingy (chupathingy.exe) from 0.9.0 (0.9.0 and 0.9.1 also had a
    # small halo, halo.exe, that started it: port/linux/src/rename_stub.h)
    "linux": ["build/linux/chupathingy", "build/linux/libSDL3.so.0"],
    # the native 64-bit build (ninja linux64; tools/linux64_build.py)
    "linux64": ["build/linux64/chupathingy", "build/linux64/libSDL3.so.0"],
    # the Steam Deck's own build: ninja linux64 configured with --steam-deck
    # (BUILT_AS), with its launcher and notes (STEAM_DECK_FILES)
    "steamdeck": ["build/linux64/chupathingy", "build/linux64/libSDL3.so.0"],
    # the native 64-bit FreeBSD build (ninja freebsd64; tools/unix64_build.py),
    # built on FreeBSD: SDL3 is the system's package (pkg install sdl3), not
    # brought along
    "freebsd64": ["build/freebsd64/chupathingy"],
    "windows": ["build/windows/chupathingy.exe", "build/windows/SDL3.dll"],
    # the native 64-bit build (ninja windows64; tools/windows_build.py)
    "windows64": ["build/windows64/chupathingy.exe", "build/windows64/SDL3.dll"],
    # the Android app (ninja android64; tools/android64_build.py): its APK,
    # below
    "android64": [],
    # the application (universal and self-contained: --portable), whole
    "macos": ["build/macos/ChupathingyCE.app"],
    # the dedicated server (ninja server-<arch>; tools/server_build.py)
    "server-x86": ["build/server-x86/chupathingyce-server"],
    "server-x64": ["build/server-x64/chupathingyce-server"],
    "server-arm64": ["build/server-arm64/chupathingyce-server"],
    # the Windows one (ninja server-windows64; tools/windows_build.py)
    "server-windows64": ["build/server-windows64/chupathingyce-server.exe"],
}
# the builds made by another's ninja target, with options of their own
BUILT_AS = {"steamdeck": "linux64"}
# the Steam Deck's launcher and its notes, beside the game (port/linux/steamdeck)
# (packaged: the file that makes it a packaged install, packaged_install.h:
# it is updated by downloading the next one, its data and settings in
# ~/.local/share/chupathingyce)
STEAM_DECK_FILES = ["port/linux/steamdeck/chupathingy-deck.sh", "port/linux/steamdeck/README-steamdeck.txt",
    "port/linux/steamdeck/packaged"]
# RecompLauncher's description of the game (recomplauncher.com's format),
# copied into each desktop download and the AppImage's root
RECOMPLAUNCHER_FILE = "recomplauncher.json"
# the servers' Alpine Linux (--alpine), and Docker's name for each one's
# architecture
ALPINE_IMAGE = "alpine:3.22"
# (libstdc++-dev: the C++ library's static archive, for a Halo 2 server's Jolt
# Physics, tools/server_build.py)
ALPINE_PACKAGES = ["clang", "lld", "llvm", "gcc", "libstdc++-dev", "musl-dev", "linux-headers", "python3", "samurai",
                   "ccache"]
DOCKER_PLATFORMS = {"server-x86": "linux/386", "server-x64": "linux/amd64", "server-arm64": "linux/arm64"}
# each Android build's Gradle output folder (app/build.gradle) and its
# Gradle options
ANDROID_BUILDS = {
    "android64": ("port/android/app/build-native64/outputs/apk", []),
}


def run(command, cwd=ROOT):
    print("+", " ".join(str(part) for part in command), flush=True)
    subprocess.run([str(part) for part in command], cwd=cwd, check=True)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("platform", choices=sorted(OUTPUTS))
    parser.add_argument("config", choices=["debug", "release"])
    parser.add_argument("--alpine", action="store_true",
                        help="a server: build it in Alpine Linux's Docker container (musl, static)")
    parser.add_argument("--without-ragdolls", action="store_true",
                        help="without ragdolls and their Jolt Physics (configure.py --without-ragdolls)")
    parser.add_argument("--window-rebase", action="store_true",
                        help="windows: the Xbox memory window wherever it fits (configure.py --window-rebase), "
                        "as Chupathingy32's Windows build has it")
    parser.add_argument("--halo2", action="store_true",
                        help="a 64-bit server with Halo 2 mode (configure.py --halo2), for a Halo 2 server's image")
    args = parser.parse_args()
    server = args.platform.startswith("server-")
    # (the ninja target and build folder: build/<target>)
    target = BUILT_AS.get(args.platform, args.platform)
    if args.halo2 and args.platform not in ("server-x64", "server-arm64"):
        parser.error("--halo2 is for the 64-bit servers (the desktop builds and android64 always have it)")
    if args.alpine:
        if not server:
            parser.error("--alpine builds the servers only")
        return alpine_build(args.platform, args.config, args.halo2)

    configure = [sys.executable, "configure.py", "--portable"]
    if server:
        # (the profiles are the 32-bit game's, which the servers' clang may
        # not read; a server's work is light)
        configure.append("--pgo=off")
    if args.config == "release":
        configure.append("--release")
    else:
        configure += ["--lto=off", "--pgo=off"]
    launcher = os.environ.get("CI_COMPILER_LAUNCHER")
    if launcher:
        configure += ["--compiler-launcher", launcher]
    if args.without_ragdolls:
        configure.append("--without-ragdolls")
    # (the desktop 64-bit builds and the 64-bit Android app carry Halo 2
    # mode, which stays off until the player picks it: configure.py --halo2)
    if target in ("macos", "linux64", "windows64", "android64") or args.halo2:
        configure.append("--halo2")
    if args.platform == "steamdeck":
        configure.append("--steam-deck")
    # (CI_VITA_SETUP_TOOL=1: Warthog Vita Setup, the PS Vita's PC tool, in place of the game: configure.py
    # --vita-setup-tool; .github/workflows/vita-setup-tool.yml)
    if os.environ.get("CI_VITA_SETUP_TOOL") == "1" and args.platform in ("macos", "linux64", "windows64"):
        configure.append("--vita-setup-tool")
    if args.window_rebase:
        if args.platform != "windows":
            parser.error("--window-rebase builds the 32-bit Windows build only")
        configure.append("--window-rebase")
    # a release is VERSION's, and nothing else is one
    if release_build() and version() != base_version():
        print(f"error: a release build of {version()}, but VERSION is {base_version()}", file=sys.stderr)
        return 1
    print(f"version {version()}{' (a release)' if release_build() else ''}", flush=True)
    run(configure)

    apk_names = {}
    if args.platform in ANDROID_BUILDS:
        # the native part, then the app around it (Gradle's variant of the
        # same name), named for its signature
        run(["ninja", args.platform])
        gradlew = "gradlew.bat" if os.name == "nt" else "./gradlew"
        apks, options = ANDROID_BUILDS[args.platform]
        signed_apk = f"{apks}/{args.config}/app-{args.config}.apk"
        # (what Gradle calls the release build without a key: app/build.gradle)
        unsigned_apk = f"{apks}/release/app-release-unsigned.apk"
        for stale in (signed_apk, unsigned_apk):
            (ROOT / stale).unlink(missing_ok=True)
        run([gradlew, "--console=plain", "-q", *options, f"assemble{args.config.capitalize()}"],
            cwd=ROOT / "port/android")
        if (ROOT / "port/android/keystore.properties").exists():
            apk, name = signed_apk, f"chupathingyce-{args.platform}-{args.config}.apk"
        elif args.config == "debug":
            apk, name = signed_apk, f"chupathingyce-{args.platform}-debug-testkey.apk"
        else:
            apk, name = unsigned_apk, f"chupathingyce-{args.platform}-release-unsigned.apk"
        outputs = [apk]
        apk_names[apk] = name
    else:
        run(["ninja", target])
        outputs = OUTPUTS[args.platform]

    if server:
        return server_dist(args.platform, args.config, outputs[0])

    dist = ROOT / "dist" / f"chupathingyce-{args.platform}-{args.config}"
    if dist.exists():
        shutil.rmtree(dist)
    dist.mkdir(parents=True)
    for output in outputs:
        if (ROOT / output).is_dir():
            # (a bundle: its symbolic links as they are, for its signature)
            shutil.copytree(ROOT / output, dist / Path(output).name, symlinks=True)
        else:
            shutil.copy2(ROOT / output, dist / apk_names.get(output, Path(output).name))
        print(f"{output} -> {dist.relative_to(ROOT)}", flush=True)
    if args.platform in ("windows", "windows64"):
        # the symbols of chupathingy.exe and SDL3.dll, apart (players do not need
        # them): tools/symbolize_crash.py reads debug.txt's crash lines and
        # the crash reports' calls (port/windows/src/win32_crash.c) with
        # them, and a debugger the reports' minidumps; chupathingy.map, the
        # linker's map, names the functions without LLVM's tools
        symbols = ROOT / "dist" / f"chupathingyce-{args.platform}-{args.config}-symbols"
        sdl_arch = "x64" if args.platform == "windows64" else "x86"
        if symbols.exists():
            shutil.rmtree(symbols)
        symbols.mkdir(parents=True)
        # (and the program itself, which llvm-symbolizer reads the PDB
        # through: the download's, so the symbols are whole on their own)
        for pdb in [ROOT / f"build/{args.platform}/chupathingy.pdb", ROOT / f"build/{args.platform}/chupathingy.map",
                    ROOT / f"build/{args.platform}/chupathingy.exe",
                    *sorted((ROOT / "build/windows/third_party").glob(f"SDL3-*/lib/{sdl_arch}/SDL3.pdb"))]:
            shutil.copy2(pdb, symbols)
            print(f"{pdb.relative_to(ROOT)} -> {symbols.relative_to(ROOT)}", flush=True)
        write_build_ids(symbols)
    keep_native_symbols(args.platform, args.config)
    write_licenses(dist, "game", game_features(target))
    if args.platform == "steamdeck":
        for name in STEAM_DECK_FILES:
            shutil.copy2(ROOT / name, dist / Path(name).name)
            print(f"{name} -> {dist.relative_to(ROOT)}", flush=True)
    # internet play's MQTT brokers, a file beside the game (network.brokers_file;
    # Android's APK has its own copy; the macOS application reads its settings
    # folder in Application Support, never beside the app, so it uses the
    # game's built-in list)
    if args.platform not in ANDROID_BUILDS and args.platform != "macos":
        shutil.copy2(ROOT / "port/assets/network/brokers.txt", dist / "brokers.txt")
    # RecompLauncher's file (#2464), at the top of every desktop download,
    # beside the game: the launcher reads it only from a release, so each
    # release carries the repository's copy as it is then
    if args.platform not in ANDROID_BUILDS:
        shutil.copy2(ROOT / RECOMPLAUNCHER_FILE, dist / RECOMPLAUNCHER_FILE)
    return no_player_files(dist)


def no_player_files(dist: Path) -> int:
    """1, with each named, if dist holds a player's own file (config.toml, a
    log, a save: tools/package_check.py), which an update would put over the
    player's (#2029)"""
    found = package_check.check([dist])
    for line in found:
        print(f"error: a player's own file in a release package: {line}", file=sys.stderr)
    return 1 if found else 0


def game_features(platform: str) -> list:
    """the parts only some games have (tools/third_party_notices.py): the
    SDL3 library (every build but FreeBSD's, whose SDL3 is the system's
    package), the movies' FFmpeg when the build made it (all but one
    configured --without-ffmpeg: tools/ffmpeg_build.py) with libva's headers
    on Linux, the bgfx renderer of
    the 64-bit desktop builds when built, its Vulkan back end on Linux,
    FreeBSD and Windows, and its SPIRV-Cross on macOS and 64-bit Windows"""
    features = [] if platform == "freebsd64" else ["sdl3"]
    if ffmpeg_built(platform):
        features.append("ffmpeg")
        # (Linux: libva's headers, which its VAAPI is built with)
        if (ROOT / "build" / platform / "ffmpeg" / "va" / "libva_loader.a").is_file():
            features.append("libva")
    if (ROOT / "build" / platform / "bgfx").is_dir():
        features.append("bgfx")
        if platform in ("linux64", "windows64", "freebsd64"):
            features.append("vulkan")
        if platform in ("macos", "windows64"):
            features.append("spirv-cross")
    return features


def ffmpeg_built(platform: str) -> bool:
    """whether this build linked the movies' FFmpeg: its libraries are in its
    build folder (build/<platform>/ffmpeg, or ffmpeg-<arch> for each of the
    macOS application's architectures)"""
    folder = ROOT / "build" / platform
    return any(path.is_file() for pattern in ("ffmpeg/build/libavcodec/libavcodec.a",
                                              "third_party/ffmpeg-*/build/libavcodec/libavcodec.a")
               for path in folder.glob(pattern))


def write_licenses(dist: Path, package: str, features: list) -> None:
    """the two license files every download carries: Chupathingy's own
    (GPL-3.0-or-later), which asks every copy to carry it, and
    THIRD-PARTY-NOTICES.txt, the notices and license texts of everything
    else built in (tools/third_party_notices.py, port/notices)"""
    shutil.copy2(ROOT / "LICENSE", dist / "LICENSE.txt")
    third_party_notices.write(dist / third_party_notices.NAME, package, features)
    for warning in third_party_notices.check_fetched():
        print(f"warning: {warning}", flush=True)
    print(f"LICENSE.txt, {third_party_notices.NAME} ({package}: {', '.join(features) or 'no extras'})"
          f" -> {dist.relative_to(ROOT)}", flush=True)


def alpine_build(platform: str, config: str, halo2: bool = False) -> int:
    """the server, built by this script in Alpine's container of its
    architecture with the checkout mounted in it (and its compile cache,
    with CCACHE_DIR in the checkout)"""
    environment = []
    for name in ("CI_COMPILER_LAUNCHER", "CCACHE_DIR", "CCACHE_BASEDIR", "CCACHE_MAXSIZE", "HALO_VERSION",
                 "HALO_RELEASE_BUILD"):
        value = os.environ.get(name)
        if not value:
            continue
        # (the checkout is /src in the container)
        if name in ("CCACHE_DIR", "CCACHE_BASEDIR") and Path(value).resolve().is_relative_to(ROOT):
            value = (Path("/src") / Path(value).resolve().relative_to(ROOT)).as_posix()
        environment += ["-e", f"{name}={value}"]
    # (the checkout's commit, which git in the container may not read: the
    # checkout's owner is another user there)
    environment += ["-e", f"HALO_COMMIT={commit()}"]
    script = f"apk add --no-cache -q {' '.join(ALPINE_PACKAGES)} && python3 tools/ci_build.py {platform} {config}{' --halo2' if halo2 else ''}"
    # (--pull=always: the image is one tag for every architecture, and Docker
    # runs one already there as it is, so after an x86 build the x64 one
    # would build in the x86 container)
    run(["docker", "run", "--rm", "--pull=always", "--platform", DOCKER_PLATFORMS[platform], "-v", f"{ROOT}:/src",
         "-w", "/src", *environment, ALPINE_IMAGE, "sh", "-c", script])
    return 0


def write_build_ids(symbols: Path) -> None:
    """build-ids.txt in a build's kept symbols: each program's build ID, the
    one its crash reports send (port/linux/src/crash_report.h), with the
    version and commit, so a report finds its symbols by its build_id
    (tools/symbolize_crash.py checks them against each other)"""
    sys.path.insert(0, str(ROOT / "tools"))
    import symbolize_crash  # noqa: E402

    lines = [f"# {version()} {commit()}"]
    for path in sorted(symbols.iterdir()):
        identity = None
        if path.suffix.lower() in (".exe", ".dll"):
            identity = symbolize_crash.pe_codeview_id(path.read_bytes())
        elif path.suffix.lower() == ".dsym":
            for arch, uuid in sorted(symbolize_crash.macho_uuids(path).items()):
                lines.append(f"{path.name} {arch} {uuid}")
            continue
        elif path.is_file() and path.read_bytes()[:4] == b"\x7fELF":
            identity = symbolize_crash.elf_build_id(path.read_bytes())
        if identity:
            lines.append(f"{path.name} {identity}")
    (symbols / "build-ids.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
    print("\n".join(lines), flush=True)


def keep_native_symbols(platform: str, config: str) -> None:
    """dist/chupathingyce-<platform>-<config>-symbols for the builds that are
    not Windows': the Linux programs with their debug information (the
    download carries it too), the Mac application's .dSYM (its program holds
    only a map to the objects, which are gone after the build), and the
    Android app's native libraries as linked, before the build strips the
    app's copies. Kept by the
    release workflow for crash reports; never part of a download."""
    symbols = ROOT / "dist" / f"chupathingyce-{platform}-{config}-symbols"
    if platform in ("linux", "linux64", "freebsd64", "steamdeck"):
        files = [ROOT / f"build/{BUILT_AS.get(platform, platform)}/chupathingy"]
    elif platform == "android64":
        # (as linked, with their debug information: tools/android64_build.py
        # strips the app's copies)
        files = sorted((ROOT / f"build/{platform}/symbols").glob("*/*.so"))
    elif platform == "macos":
        files = []
    else:
        return
    if symbols.exists():
        shutil.rmtree(symbols)
    symbols.mkdir(parents=True)
    for file in files:
        shutil.copy2(file, symbols)
        print(f"{file.relative_to(ROOT)} -> {symbols.relative_to(ROOT)}", flush=True)
    if platform == "macos":
        for program in sorted((ROOT / "build/macos/ChupathingyCE.app/Contents/MacOS").iterdir()):
            if program.is_file():
                # (a failure is a warning: the release does not wait on symbols)
                result = subprocess.run(["dsymutil", str(program), "-o", str(symbols / f"{program.name}.dSYM")])
                if result.returncode != 0:
                    print(f"warning: dsymutil failed for {program.name}", flush=True)
    write_build_ids(symbols)


def strip_debug(program: Path) -> None:
    """removes a program's debug information (its symbols stay, for crash
    reports): llvm-strip, or binutils' strip"""
    tool = shutil.which("llvm-strip") or shutil.which("strip")
    if tool is None:
        raise SystemExit("error: no llvm-strip or strip to remove the release server's debug information")
    before = program.stat().st_size
    run([tool, "--strip-debug", program])
    print(f"{program.relative_to(ROOT)}: {before / 1e6:.1f} MB -> {program.stat().st_size / 1e6:.1f} MB "
          "(debug information removed)", flush=True)


def server_dist(platform: str, config: str, output: str) -> int:
    """dist/chupathingyce-server-linux-<arch>[-debug]: the server, its
    README and docs, its playlists, its blocked names list, its license and
    THIRD-PARTY-NOTICES.txt. The Windows one,
    dist/chupathingyce-server-windows-x64[-debug], also has start-server.bat
    and its own README.txt (server/windows), and the server's README as
    README-server.md"""
    windows = platform == "server-windows64"
    name = "chupathingyce-server-windows-x64" if windows else f"chupathingyce-server-linux-{platform[len('server-'):]}"
    dist = ROOT / "dist" / f"{name}{'' if config == 'release' else '-debug'}"
    if dist.exists():
        shutil.rmtree(dist)
    (dist / "playlists").mkdir(parents=True)
    shutil.copy2(ROOT / output, dist)
    # the full program (debug information and all), apart, for crash reports
    # (Windows': its PDB and the linker's map)
    symbols = ROOT / "dist" / f"{name}-{config}-symbols"
    if symbols.exists():
        shutil.rmtree(symbols)
    symbols.mkdir(parents=True)
    shutil.copy2(ROOT / output, symbols)
    if windows:
        for extra in (".pdb", ".map"):
            shutil.copy2((ROOT / output).with_suffix(extra), symbols)
        # (Windows' line ends, which cmd.exe's labels need)
        for source, copy in (("server/windows/start-server.bat", "start-server.bat"),
                             ("server/windows/README.txt", "README.txt")):
            text = (ROOT / source).read_text(encoding="utf-8").replace("\r\n", "\n")
            (dist / copy).write_bytes(text.replace("\n", "\r\n").encode("utf-8"))
        shutil.copy2(ROOT / "server/README.md", dist / "README-server.md")
    else:
        if config == "release":
            # a release's download without its debug information (about 20 MB
            # of 33); build/server-<arch>/ keeps the full program, and a debug
            # build ships it
            strip_debug(dist / Path(output).name)
        shutil.copy2(ROOT / "server/README.md", dist / "README.md")
        # (the settings a host changes, in one file to run: as Windows'
        # start-server.bat)
        shutil.copy2(ROOT / "server/linux/start-server.sh", dist / "start-server.sh")
        (dist / "start-server.sh").chmod(0o755)
    for playlist in sorted((ROOT / "server/playlists").glob("*.txt")):
        shutil.copy2(playlist, dist / "playlists")
    # the docs the README links to (the example custom game type a playlist
    # above plays is not a file here: admin/ is the host's, and the server
    # writes it there at its first start, server_admin_first_start)
    (dist / "docs").mkdir()
    for page in sorted((ROOT / "server/docs").glob("*.md")):
        shutil.copy2(page, dist / "docs")
    # (sv_name_filter's list, read from the data folder)
    shutil.copy2(ROOT / "port/linux/host/blocked_names.txt", dist / "blocked_names.txt")
    write_build_ids(symbols)
    write_licenses(dist, "server", [])
    print(f"{output} -> {dist.relative_to(ROOT)}", flush=True)
    return no_player_files(dist)


if __name__ == "__main__":
    sys.exit(main())
