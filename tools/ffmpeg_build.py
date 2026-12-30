"""FFmpeg for the desktop builds: the movies' decoder.

The port plays the movies through the game's own entry points
(port/linux/src/bink_ffmpeg.c) over FFmpeg, and FFmpeg is not on every build
machine (and a 32-bit build cannot take a 64-bit system's). This builds the
five libraries (LGPL, no GPL parts) for the build the port makes, static: the
32-bit Linux build (x86, against the Debian 11 i386 system root of
tools/linux_sysroot.py), the 64-bit Linux build, each architecture of the
macOS application and the two Windows builds (clang for the MSVC target, as
the game itself is built: tools/windows_build.py; FFmpeg's configure and make
run under MSYS2's shell there). The Android guest's is tools/android_ffmpeg.py, through
that build's own pipeline.

Only what the movies use is built: the Bink demuxer, its video and audio
decoders, the file protocol, swscale (the frame to the texture's BGRA) and
swresample (the sound to the mixer's 16-bit stereo). Every other demuxer,
decoder, parser, filter and protocol is left out (--disable-everything), so
the libraries cannot open anything but a Bink file on disk. No assembly, no
network, no programs, and no threads: the movies decode synchronously.

Clips (port/linux/src/capture_clips.c) add the MP4 muxer and two encoders,
AAC and MPEG-4 Part 2 (FFmpeg's own, LGPL); on macOS the hardware H.264
encoder through VideoToolbox, which needs FFmpeg's threads there; on
Windows the system's H.264 encoder through Media Foundation (mfplat.dll is
loaded when a clip encoder opens, so a Windows without it, an N edition,
still starts); and on Linux the GPU's H.264 encoder through VAAPI. libva
(MIT) is not linked there: FFmpeg's VAAPI is built against libva's headers
from its release tarball, and its calls go to a loader of ours
(port/linux/src/va_loader/va_loader.c) that finds the system's libva.so.2
and libva-drm.so.2 when they are first used, so the game starts without
them. The loader is built here into libva_loader.a, which a pkg-config of
this script's own offers to FFmpeg's configure as libva and libva-drm, and
which the game links (tools/linux_build.py). Nothing GPL: no x264.

The libraries are called from the game's own units, so they are built with the
same ABI those units have (the build passes them with --flags): on 32-bit x86
the port's flags change how structures are laid out and how they come back from
a function (-malign-double, -freg-struct-return), and one mismatch is a crash
inside a call that returns a small structure, such as av_guess_frame_rate.

Usage: ffmpeg_build.py <build directory> [--target-os linux|darwin|win32|win64] [--arch x86|x86_64|aarch64]
                       [--sysroot <sysroot>] [--cc <compiler>]
                       [--target "<the compiler's target flags>"] [--flags "<the port's ABI flags>"]

The defaults are the 32-bit Linux build's: --target-os linux --arch x86
--target "--target=i686-linux-gnu -m32".
"""

import os
import shutil
import subprocess
import sys
import tarfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import download  # noqa: E402

FFMPEG_VERSION = "7.1"
FFMPEG_URLS = [
    f"https://ffmpeg.org/releases/ffmpeg-{FFMPEG_VERSION}.tar.xz",
    # (the same tarball on Beyond Linux From Scratch's mirror; the digest below decides)
    f"https://ftp.osuosl.org/pub/blfs/conglomeration/ffmpeg/ffmpeg-{FFMPEG_VERSION}.tar.xz",
]
FFMPEG_SHA256 = "40973d44970dbc83ef302b0609f2e74982be2d85916dd2ee7472d30678a7abe6"
# (the release's own tarball: this is the digest of the file signed by the
# FFmpeg release signing key, B4322F04D67658D8)
# what the link takes (tools/linux_build.py)
LIBRARIES = ["libavformat", "libavcodec", "libswscale", "libswresample", "libavutil"]

# libva's headers, for FFmpeg's VAAPI on Linux (the release tarball, signed by
# its maintainers' key; the digest below decides)
LIBVA_VERSION = "2.22.0"
LIBVA_URLS = [
    f"https://github.com/intel/libva/releases/download/{LIBVA_VERSION}/libva-{LIBVA_VERSION}.tar.bz2",
]
LIBVA_SHA256 = "e3da2250654c8d52b3f59f8cb3f3d8e7fb1a2ee64378dbc400fbc5663de7edb8"
# the loader the game links in libva's place, and its archive (in <build
# directory>/va: tools/linux_build.py)
VA_LOADER = Path(__file__).resolve().parent.parent / "port/linux/src/va_loader/va_loader.c"
VA_LOADER_ARCHIVE = "libva_loader.a"

# FFmpeg's configure asks pkg-config for libva and libva-drm (their flags, their
# libraries, their headers' folder): this answers for both with the loader and
# libva's headers, and for nothing else
PKG_CONFIG = """#!/bin/sh
# (tools/ffmpeg_build.py's: libva and libva-drm as FFmpeg's configure asks)
known=0
answer=
for argument in "$@"; do
    case "$argument" in
        --version) echo 0.29.2; exit 0 ;;
        --cflags|--cflags-only-I) answer="-I{include}" ;;
        --libs) answer="-L{folder} -lva_loader -ldl -lpthread" ;;
        --variable=includedir) answer="{include}" ;;
        libva|libva-drm) known=1 ;;
    esac
done
[ "$known" = 1 ] || exit 1
[ -n "$answer" ] && echo "$answer"
exit 0
"""


# Windows: MSYS2's shell, which FFmpeg's configure and make need (the runner
# image has it; its make comes from pacman, .github/workflows/build.yml)
MSYS2_BASH = Path(os.environ.get("MSYS2_ROOT", r"C:\msys64")) / "usr" / "bin" / "bash.exe"


def msys_path(path):
    """a Windows path as MSYS2 spells it (C:\\a\\b is /c/a/b): make cannot take
    a drive's colon in its paths"""
    text = str(path).replace("\\", "/")
    if len(text) > 1 and text[1] == ":":
        text = f"/{text[0].lower()}{text[2:]}"
    return text


def run(command, **kwargs):
    if sys.platform == "win32":
        # (through MSYS2's login shell, which keeps the runner's PATH, where
        # clang and LLVM's tools are)
        import shlex
        env = dict(os.environ, MSYS2_PATH_TYPE="inherit", CHERE_INVOKING="1", MSYSTEM="MSYS")
        line = " ".join(shlex.quote(msys_path(part) if isinstance(part, Path) else str(part))
                        for part in command)
        subprocess.run([str(MSYS2_BASH), "-lc", line], check=True, env=env, **kwargs)
        return
    subprocess.run([str(part) for part in command], check=True, **kwargs)


def fetch(root):
    """the FFmpeg source, once"""
    source = root / "src"
    if (source / "configure").is_file():
        return source
    archive = download.DOWNLOADS / f"ffmpeg-{FFMPEG_VERSION}.tar.xz"
    print(f"{Path(__file__).name}: FFmpeg {FFMPEG_VERSION} ({archive.name})")
    download.fetch_file(FFMPEG_URLS, archive, FFMPEG_SHA256)
    with tarfile.open(archive) as tar:
        tar.extractall(root)
    (root / f"ffmpeg-{FFMPEG_VERSION}").rename(source)
    return source


def libva(root, compiler, flags):
    """libva for FFmpeg's VAAPI (Linux), in root/va: its headers (include/va),
    the loader built into libva_loader.a, and the pkg-config that offers them
    (returned)"""
    folder = root / "va"
    source = folder / "src"
    if not (source / "va" / "va.h").is_file():
        archive = download.DOWNLOADS / f"libva-{LIBVA_VERSION}.tar.bz2"
        print(f"{Path(__file__).name}: libva {LIBVA_VERSION} ({archive.name}, its headers)")
        download.fetch_file(LIBVA_URLS, archive, LIBVA_SHA256)
        with tarfile.open(archive) as tar:
            tar.extractall(folder)
        if source.exists():
            shutil.rmtree(source)
        (folder / f"libva-{LIBVA_VERSION}").rename(source)
    include = folder / "include"
    (include / "va").mkdir(parents=True, exist_ok=True)
    # (<va/va_drm.h> is in drm/ in the source; FFmpeg includes it from va/)
    for header in [*sorted((source / "va").glob("*.h")), source / "va" / "drm" / "va_drm.h"]:
        copy = include / "va" / header.name
        if not copy.is_file() or copy.read_bytes() != header.read_bytes():
            shutil.copyfile(header, copy)
    # the loader, rewritten only when it changes (the game relinks after it)
    built = folder / "build"
    built.mkdir(exist_ok=True)
    run([compiler, *flags, "-std=gnu11", "-O2", "-I", include, "-c", VA_LOADER,
         "-o", built / "va_loader.o"])
    archiver = shutil.which("llvm-ar") or "ar"
    fresh = built / VA_LOADER_ARCHIVE
    if fresh.exists():
        fresh.unlink()
    run([archiver, "rcsD", fresh, built / "va_loader.o"])
    archive = folder / VA_LOADER_ARCHIVE
    if not archive.is_file() or archive.read_bytes() != fresh.read_bytes():
        shutil.copyfile(fresh, archive)
    script = folder / "pkg-config"
    text = PKG_CONFIG.format(include=include, folder=folder)
    if not script.is_file() or script.read_text() != text:
        script.write_text(text)
    script.chmod(0o755)
    return script


def main():
    arguments = [argument for argument in sys.argv[1:] if not argument.startswith("--")]
    if not arguments:
        raise SystemExit(__doc__)
    root = Path(arguments[0]).resolve()
    sysroot_argument = sys.argv[sys.argv.index("--sysroot") + 1] if "--sysroot" in sys.argv else None
    compiler = sys.argv[sys.argv.index("--cc") + 1] if "--cc" in sys.argv else "clang"
    abi = sys.argv[sys.argv.index("--flags") + 1].split() if "--flags" in sys.argv else []
    target_os = sys.argv[sys.argv.index("--target-os") + 1] if "--target-os" in sys.argv else "linux"
    arch = sys.argv[sys.argv.index("--arch") + 1] if "--arch" in sys.argv else "x86"
    target = (sys.argv[sys.argv.index("--target") + 1].split() if "--target" in sys.argv
              else ["--target=i686-linux-gnu", "-m32"])
    root.mkdir(parents=True, exist_ok=True)
    sysroot = Path(sysroot_argument).resolve() if sysroot_argument else None

    source = fetch(root)
    print(f"ffmpeg_build.py: FFmpeg {FFMPEG_VERSION} in {source} ({target_os}, {arch})")

    build = root / "build"
    # (the port's own target, and against its system root when it has one, so
    # that the libraries are the ones the build links to)
    sysroot_flags = []
    if sysroot:
        multiarch = "i386-linux-gnu" if arch == "x86" else f"{arch}-linux-gnu"
        sysroot_flags = [f"--sysroot={sysroot}", "-isystem", f"{sysroot}/usr/include/{multiarch}",
                         "-L", f"{sysroot}/usr/lib/{multiarch}"]
    windows = target_os in ("win32", "win64")
    # (Windows: LLVM's archiver, and lld for configure's test programs, as the
    # game links)
    windows_tools = ["--ar=llvm-ar", "--nm=llvm-nm", "--ranlib=llvm-ranlib"] if windows else []
    # (Android: the NDK's archiver, beside its clang. A Mac's own ar and
    # ranlib take the ELF objects but write an empty archive, and the app's
    # link then misses every av_* symbol)
    if target_os == "android":
        bin_dir = Path(compiler).resolve().parent
        windows_tools = [f"--ar={bin_dir / 'llvm-ar'}", f"--nm={bin_dir / 'llvm-nm'}",
                         f"--ranlib={bin_dir / 'llvm-ranlib'}", f"--strip={bin_dir / 'llvm-strip'}"]
    link_flags = ["-fuse-ld=lld"] if windows else []
    # (Linux: libva's headers and the loader in its place, for VAAPI)
    pkg_config = libva(root, compiler, target + abi + sysroot_flags) if target_os == "linux" else None
    configure = [source / "configure",
                 f"--prefix={msys_path(root / 'out') if windows else root / 'out'}",
                 f"--target-os={target_os}", f"--arch={arch}", "--enable-cross-compile",
                 f"--cc={compiler}",
                 # (-ffp-contract=off: no multiply and add fused into one rounding where the CPU has the instruction -
                 # clang does so by default on arm64, an x86-64 baseline has none -, so the decoders' floats, and the
                 # Vita's sound packs made from them, are the same bytes on every computer)
                 "--extra-cflags=" + " ".join(target + abi + sysroot_flags + ["-ffp-contract=off"]),
                 "--extra-ldflags=" + " ".join(target + link_flags + sysroot_flags),
                 *windows_tools,
                 # (FreeBSD has no gcc: its own cc builds configure's host tools)
                 *(["--host-cc=cc"] if target_os == "freebsd" else []),
                 "--disable-everything", "--disable-programs", "--disable-doc",
                 "--disable-network", "--disable-autodetect", "--disable-asm",
                 "--disable-shared", "--enable-static", "--disable-debug", "--enable-small",
                 "--disable-avfilter", "--disable-avdevice", "--disable-postproc",
                 "--disable-linux-perf", *([] if target_os == "darwin" else ["--disable-pthreads"]),
                 "--disable-w32threads",
                 # (the video decoder's configure name is "bink": "binkvideo" is only its
                 # codec id)
                 "--enable-demuxer=bink",
                 "--enable-decoder=bink,binkaudio_dct,binkaudio_rdft",
                 # (Halo 3 mode: the Xbox 360's sounds are XMA2 - wmapro's
                 # decoders, LGPL; halo3 branch only, droppable)
                 "--enable-decoder=xma1,xma2",
                 "--enable-protocol=file", "--enable-swscale", "--enable-swresample",
                 # (clips, port/linux/src/capture_clips.c: the MP4 muxer, AAC for
                 # the sound and MPEG-4 Part 2 for the picture where the system
                 # has no hardware encoder FFmpeg can drive; all LGPL)
                 "--enable-muxer=mp4", "--enable-encoder=aac,mpeg4",
                 # (macOS: the hardware's H.264 through VideoToolbox, which needs
                 # FFmpeg's threads; the movies still decode on the caller's)
                 *(["--enable-videotoolbox", "--enable-encoder=h264_videotoolbox"] if target_os == "darwin" else []),
                 # (Windows: the system's H.264 through Media Foundation, which
                 # browsers and Discord play where they don't play MPEG-4 Part 2;
                 # the link takes mfuuid, ole32 and strmiids, port/windows/port.json)
                 *(["--enable-mediafoundation", "--enable-encoder=h264_mf"] if windows else []),
                 # (Linux: the GPU's H.264 through VAAPI, libva loaded when
                 # first used: the loader above)
                 *(["--enable-vaapi", "--enable-encoder=h264_vaapi", f"--pkg-config={pkg_config}"]
                   if pkg_config else []),
                 # (a shared library's, the 64-bit Android app's: position independent)
                 *(["--enable-pic"] if "-fPIC" in target else [])]
    stamp = root / "configure.stamp"
    if stamp.is_file() and stamp.read_text() != "\n".join(str(part) for part in configure):
        # (the options changed: the whole build starts over, generated sources
        # such as libavcodec/codec_list.c among them)
        shutil.rmtree(build)
    if not (build / "config.h").is_file():
        build.mkdir(parents=True, exist_ok=True)
        with open(root / "configure.log", "w") as log:
            run(configure, cwd=build, stdout=log, stderr=subprocess.STDOUT)
        stamp.write_text("\n".join(str(part) for part in configure))
    # (VAAPI asked for and not found is configure's silence: said here)
    if pkg_config and "#define CONFIG_H264_VAAPI_ENCODER 1" not in (build / "config_components.h").read_text():
        log = build / "ffbuild" / "config.log"
        print("\n".join(log.read_text(errors="replace").splitlines()[-40:]) if log.is_file() else "")
        raise SystemExit(f"ffmpeg_build.py: no h264_vaapi encoder in this FFmpeg (see {log})")

    print(f"ffmpeg_build.py: building with {compiler}")
    # (FFmpeg's makefiles are GNU make's: on the BSDs, `make` is BSD make and
    # GNU make is `gmake`)
    make = "gmake" if sys.platform.startswith(("freebsd", "openbsd", "netbsd", "dragonfly")) else "make"
    with open(root / "build.log", "w") as log:
        try:
            run([make, "-j", str(os.cpu_count() or 4)], cwd=build, stdout=log, stderr=subprocess.STDOUT)
        except subprocess.CalledProcessError:
            # (the compiler's own words are the only clue to a failure, and this
            # log is their only home: show the tail before giving up)
            print(f"ffmpeg_build.py: make failed, the tail of {root / 'build.log'}:")
            print("\n".join((root / "build.log").read_text(errors="replace").splitlines()[-40:]))
            raise

    missing = [library for library in LIBRARIES if not (build / library / f"{library}.a").is_file()]
    if missing:
        raise SystemExit("ffmpeg_build.py: missing " + ", ".join(missing))
    # (the stamp tools/linux_build.py waits for: the headers exist from here,
    # whatever the build's order; written only when its content changes, so that
    # a rebuild of these libraries does not relink the whole game)
    game_stamp = root / "ffmpeg.stamp"
    content = "\n".join(LIBRARIES) + "\n"
    if not game_stamp.is_file() or game_stamp.read_text() != content:
        game_stamp.write_text(content)
    print("ffmpeg_build.py: " + ", ".join(f"{library}.a" for library in LIBRARIES))


if __name__ == "__main__":
    main()
