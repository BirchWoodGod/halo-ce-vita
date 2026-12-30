"""Ninja rules for the native Windows builds (``ninja windows``, ``ninja
windows64``).

Like the Linux build (tools/linux_build.py), it compiles the game sources
with clang for 32-bit x86 Windows (i686-pc-windows-msvc), adds the platform layer shared with
Linux (``port/linux/src``) and the Windows parts in ``port/windows``, and
links ``build/windows/chupathingy.exe`` with lld. It is generated only when
configure.py runs on Windows. See port/windows/README.md for the design.

``ninja windows64`` compiles the same units for x64 Windows
(x86_64-pc-windows-msvc) into ``build/windows64/chupathingy.exe``, with the 64-bit
builds' code paths (HALO_64BIT: source/cseries/xbox_address.h), as
``ninja linux64`` and ``ninja macos`` have them. Both play Halo PC's Custom
Edition maps (HALO_CUSTOM_EDITION).

``ninja server-windows64`` builds the dedicated server for x64 Windows
(build/server-windows64/chupathingyce-server.exe; server/windows/README.txt):
the 64-bit units with the server's (tools/server_build.py's) in place of
SDL's window, input and sound, a console program that links no SDL.
Windows keeps `long` 32 bits wide on x64 (LLP64), as the Xbox's compiler
did, so the sources need none of the LP64 builds' `long` rewrite
(tools/lp64_build.py).
"""

import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import urllib.request
import zipfile
from dataclasses import dataclass, replace
from pathlib import Path
from types import SimpleNamespace
from typing import Any, Dict, List, Optional, Sequence

from .version import identity_defines, release_build, resource_version, version
from .linux_build import (JOLT_CXX_FLAGS, JOLT_DEFINES, JOLT_DIR, JOLT_INCLUDES, jolt_sources, LUA_DEFINES, LUA_DIR, lua_sources, LZMA_DIR, OPUS_DIR, VOICE_SOURCE, opus_cflags, opus_sources, COMPRESSED_MAP_DEFINES, MODS_DEFINES, CUSTOM_EDITION_DEFINES, ZSTD_DEFINES, ZSTD_DIR, ZSTD_SOURCES, LINUX_PROFILE, ffmpeg_build, MBEDTLS_DIR, MINIUPNPC_DIR, OPTIMISATION, STB_DIR, WINDOWS_PROFILE,
                          XDK_INCLUDE, game_browser_defines, lto_mode, march_flag, miniupnpc_sources, pgo_mode, compile_launcher, game_defines_and_includes,
                          game_sources, musl_math_cflags, musl_math_sources, pgo_profile, profile_use_flags,
                          xdk_headers, HALO2_DEFINES, HALO2_DIR, HALO2_PORT_HEADER, HALO2_WMA_FLAGS, WMA_DIR, CELT_FLAGS, celt_sources,
                          halo2_sources)
from .bgfx_build import BgfxTarget, bgfx_build, bgfx_available, bgfx_include_flags
from .lp64_build import lp64_excluded
from .embed_assets import hud_assets_build, hud_configure_inputs, ui_fonts_build
from .host_sources import director_sources
from .modules import configure_inputs as modules_configure_inputs, manifest
from .ninja_syntax import Writer
from .server_build import (OUTPUT_NAME as SERVER_OUTPUT_NAME, SERVER_EXCLUDED, SERVER_NATIVE_SOURCES,
                           SERVER_PLATFORM_SOURCES, SERVER_WINDOWS_SOURCES, webui_build)

LINUX_DIR = Path("port/linux")
PORT_DIR = Path("port/windows")
PORT_CONFIG = PORT_DIR / "port.json"
BUILD = Path("build/windows")

SDL_VERSION = "3.4.16"
SDL_URL = (
    f"https://github.com/libsdl-org/SDL/releases/download/release-{SDL_VERSION}/"
    f"SDL3-devel-{SDL_VERSION}-VC.zip"
)
# (its SHA-256 when it was pinned: the DLL ships in the builds)
SDL_SHA256 = "1a784cb2a5c64d56fe7a62090fe9d242d9865f235e4ea9678f1a6ba4e693e7de"
THIRD_PARTY = BUILD / "third_party"
SDL_DIR = THIRD_PARTY / f"SDL3-{SDL_VERSION}"

# Flags shared by every unit. The Microsoft target gives the game the ABI it
# was written against natively: 16-bit wchar_t, MSVC structure layout,
# __declspec, calling conventions and COMDAT inline functions.
#  - 32-bit time_t, as in the Xbox's C runtime (the same on both sides of the
#    platform layer, which share struct timespec),
#  - tentative definitions shared between units (-fcommon),
#  - no optimisations that assume the absence of MSVC-tolerated UB,
#  - EBP frames (MSVC /Oy-): get_return_eip and the stack walker follow the
#    frame chain.
# the TOML parser the platform layer reads config.toml with (port_config.c)
TOML_DIR = Path("port/third_party/tomlc17")
EXPAT_DIR = Path("port/third_party/expat")
EXPAT_SOURCES = ("xmlparse.c", "xmlrole.c", "xmltok.c", "random_rand_s.c")
KCP_DIR = Path("port/third_party/kcp")
QRCODEGEN_DIR = Path("port/third_party/qrcodegen")
MONOCYPHER_DIR = Path("port/third_party/monocypher")
# the port's zlib (port/third_party/zlib/zlib_prefixed.h), which inflates
# the maps, the menus' and the HUD's PNGs and the updates
ZLIB_DIR = Path("port/third_party/zlib")
ZLIB_SOURCES = ("adler32.c", "crc32.c", "inffast.c", "inflate.c", "inftrees.c", "uncompr.c", "zutil.c")
# (its names prefixed, and the one Z_PREFIX leaves, its error messages, which
# the game's zlib names the same)
ZLIB_DEFINES = ("-DZ_PREFIX", "-Dz_errmsg=z_port_errmsg")


def updater_defines(release: bool) -> str:
    """the version's defines (port/linux/src/updater.c, the self-updater, has
    them, and gives the version to the rest): the version (tools/version.py),
    whether this build is a release's (only those look for updates), and its
    configuration; and the channel and commit (build_identity.c)"""
    flavor = "release" if release else "debug"
    return (f'-DHALO_VERSION=\\"{version()}\\" -DHALO_RELEASE_BUILD={int(release_build())} '
            f'-DHALO_BUILD_FLAVOR=\\"{flavor}\\" {identity_defines()}')

WINDOWS_ABI_FLAGS = [
    "--target=i686-pc-windows-msvc",
    "-fms-extensions",
    "-fcommon",
    "-fno-strict-aliasing",
    "-fwrapv",
    "-fno-delete-null-pointer-checks",
    "-fno-omit-frame-pointer",
    # the same floating point results on every port (every machine in a
    # system link game simulates it from the same inputs): no
    # fused multiply-adds (port/include/halo_math.h)
    "-ffp-contract=off",
    OPTIMISATION,
    "-g",
    "-gcodeview",
    "-D_USE_32BIT_TIME_T",
    "-D_CRT_SECURE_NO_WARNINGS",
    "-D_CRT_NONSTDC_NO_WARNINGS",
    "-D_WINSOCK_DEPRECATED_NO_WARNINGS",
    # the MSVC 7 signatures the game uses: swprintf without a buffer size,
    # two-argument wcstok
    "-D_CRT_NON_CONFORMING_SWPRINTFS",
    "-D_CRT_NON_CONFORMING_WCSTOK",
]

GAME_FLAGS = [
    "-std=gnu89",
    "-w",
    "-Wno-error=incompatible-pointer-types",
    "-Wno-error=incompatible-function-pointer-types",
    "-Wno-error=int-conversion",
    "-Wno-error=implicit-function-declaration",
    "-Wno-error=implicit-int",
    "-Wno-error=return-type",
]

PLATFORM_FLAGS = [
    "-std=gnu11",
    "-DHALO_LINUX_PLATFORM_LAYER",
    "-Wall",
    "-Wno-unused-function",
    "-Wno-unknown-pragmas",
    "-Wno-microsoft-anon-tag",
    "-Wno-pragma-pack",
    "-Wno-ignored-attributes",
    "-Wno-duplicate-decl-specifier",
    "-Wno-missing-braces",
    "-Wno-unused-variable",
    "-Wno-ignored-pragmas",
    "-Wno-microsoft-enum-forward-reference",
    "-Wno-language-extension-token",
]

# port/windows/src/win32_*.c talk to Windows only: they see the Windows SDK
# instead of the Xbox SDK (the two define the same names differently).
WIN32_FLAGS = [
    "-std=gnu11",
    "-DWIN32_LEAN_AND_MEAN",
    "-DNOMINMAX",
    "-D_WIN32_WINNT=0x0A00",
    "-Wall",
]

# The conversions that truncate a 64-bit pointer, errors in the 64-bit
# build: each is a place that still treats an Xbox address as a pointer or
# the reverse (as in the LP64 builds, tools/lp64_build.py)
POINTER_TRUNCATION_ERRORS = [
    "-Werror=int-to-pointer-cast",
    "-Werror=pointer-to-int-cast",
    "-Werror=void-pointer-to-int-cast",
    "-Werror=int-conversion",
]


@dataclass
class WindowsTarget:
    """What the 32-bit and the 64-bit Windows builds compile differently."""
    # the build's name: its ninja target, its folder in build/, its rules' prefix
    name: str
    # the clang target
    triple: str
    # SDL's folder of libraries for it (lib/x86, lib/x64)
    sdl_arch: str
    abi_flags: List[str]
    game_flags: List[str]
    platform_flags: List[str]
    win32_flags: List[str]
    # the link's, ahead of link-time optimisation's
    ldflags: List[str]
    # the comment above its rules
    comment: str
    # FFmpeg's names for it (tools/ffmpeg_build.py: --target-os, --arch)
    ffmpeg_os: str = "win32"
    ffmpeg_arch: str = "x86"
    # optimised with a profile (pgo/): the committed ones are the 32-bit builds'
    pgo: bool = True
    # leaves out what the 64-bit builds do (port/linux/port.json "lp64")
    lp64_exclusions: bool = False
    # has the bgfx renderer (display.renderer = "bgfx": Vulkan;
    # tools/bgfx_build.py), as every 64-bit desktop build
    bgfx: bool = False
    # the dedicated server (tools/server_build.py's units, no SDL)
    server: bool = False

    @property
    def build(self) -> Path:
        return Path("build") / self.name


WINDOWS32 = WindowsTarget(
    name="windows",
    triple="i686-pc-windows-msvc",
    sdl_arch="x86",
    # Halo PC's Custom Edition maps (linux_build.py, CUSTOM_EDITION_DEFINES),
    # as the 32-bit Linux build has them: their tag cache is mapped at the
    # host address they are linked to (port/linux/src/xbox_memory.c)
    abi_flags=[*WINDOWS_ABI_FLAGS, *CUSTOM_EDITION_DEFINES, *MODS_DEFINES, *COMPRESSED_MAP_DEFINES, *LUA_DEFINES,
               f"-idirafter {LUA_DIR}"],
    game_flags=GAME_FLAGS,
    platform_flags=PLATFORM_FLAGS,
    win32_flags=WIN32_FLAGS,
    ldflags=[
        "--target=i686-pc-windows-msvc",
        "-fuse-ld=lld",
        "-g",
        # the Xbox memory window is at 0x80000000, in the upper half of the
        # 32-bit address space
        "-Wl,/LARGEADDRESSAWARE",
        "-Wl,/STACK:0x800000",
    ],
    comment="Native Windows build (ninja windows)",
)

WINDOWS64 = WindowsTarget(
    name="windows64",
    triple="x86_64-pc-windows-msvc",
    sdl_arch="x64",
    abi_flags=[
        "--target=x86_64-pc-windows-msvc",
        # (time_t is 64-bit on x64: the C runtime has no 32-bit one there)
        *(flag for flag in WINDOWS_ABI_FLAGS
          if not flag.startswith("--target=") and flag != "-D_USE_32BIT_TIME_T"),
        # the 64-bit builds' code paths (source/cseries/xbox_address.h)
        "-DHALO_64BIT",
        # Halo PC's Custom Edition maps (linux_build.py, CUSTOM_EDITION_DEFINES)
        *CUSTOM_EDITION_DEFINES,
        *MODS_DEFINES,
        *COMPRESSED_MAP_DEFINES,
        # mods' Lua scripts (linux_build.py, LUA_DEFINES)
        *LUA_DEFINES,
        f"-idirafter {LUA_DIR}",
    ],
    game_flags=[
        *(flag for flag in GAME_FLAGS if flag not in ("-w", "-Wno-error=int-conversion",
                                                      "-Wno-error=implicit-function-declaration")),
        "-ferror-limit=0",
        # -w would also hide the errors below
        "-Wno-everything",
        *POINTER_TRUNCATION_ERRORS,
        "-Werror=pointer-integer-compare",
        # an undeclared function returns int, truncating a returned pointer
        "-Werror=implicit-function-declaration",
        # (not -Werror=format, as the LP64 builds have: where they spell
        # `long` int, a %d given a long is the same size here, and the
        # sizes that differ between 32 and 64 bits are the same as theirs)
    ],
    platform_flags=[*PLATFORM_FLAGS, "-Werror=incompatible-pointer-types", *POINTER_TRUNCATION_ERRORS],
    win32_flags=[*WIN32_FLAGS, *POINTER_TRUNCATION_ERRORS],
    ldflags=[
        "--target=x86_64-pc-windows-msvc",
        "-fuse-ld=lld",
        "-g",
        # the Xbox address space is 4 GB at 1 TB (xbox_address.h), reserved
        # at start-up (port/linux/src/xbox_memory.c). High-entropy
        # randomization would spread the first allocations over the bottom
        # terabyte, up to that window; without it they stay low
        "-Wl,/HIGHENTROPYVA:NO",
        "-Wl,/STACK:0x800000",
    ],
    comment="Native 64-bit Windows build (ninja windows64)",
    ffmpeg_os="win64",
    ffmpeg_arch="x86_64",
    pgo=False,
    lp64_exclusions=True,
    bgfx=True,
)


# the dedicated server for x64 Windows (ninja server-windows64): the 64-bit
# build's units, with the server's
WINDOWS64_SERVER = replace(
    WINDOWS64,
    name="server-windows64",
    # (no mods folder on a server: port_mods.c reads archives through SDL's
    # IO, which the server does not link. Lua it has: SAPP's scripts,
    # port/linux/game/lua_sapp.c)
    abi_flags=[*(flag for flag in WINDOWS64.abi_flags if flag not in MODS_DEFINES), "-DHALO_SERVER"],
    comment="The dedicated server for 64-bit Windows (ninja server-windows64)",
    server=True,
    bgfx=False,
)


def _load_config() -> Dict[str, Any]:
    with open(PORT_CONFIG, "r", encoding="utf-8") as f:
        return json.load(f)


def windows_configure_inputs() -> List[Path]:
    """Files whose change must re-run configure.py."""
    return [Path(__file__), Path("tools/bgfx_build.py"), PORT_CONFIG, PORT_DIR / "src", LINUX_DIR / "src",
            LINUX_DIR / "game", *hud_configure_inputs(),
            # (the server's: ninja server-windows64)
            Path("tools/server_build.py"), Path("tools/embed_webui.py"), Path("port/linux/host"),
            Path("port/common/server/host"), Path("server/platform"),
            Path("server/webui"), *modules_configure_inputs()]


def _quote(path: Any) -> str:
    text = str(path).replace(os.sep, "/")
    return f'"{text}"' if " " in text else text


def fetch_sdl() -> None:
    """Downloads SDL3's Visual C++ development package (headers, import
    library and DLL) once."""
    if all((SDL_DIR / "lib" / arch / "SDL3.lib").is_file() for arch in ("x86", "x64")):
        return
    THIRD_PARTY.mkdir(parents=True, exist_ok=True)
    archive = THIRD_PARTY / f"SDL3-devel-{SDL_VERSION}-VC.zip"
    print(f"Downloading {SDL_URL}")
    with urllib.request.urlopen(SDL_URL) as response, open(archive, "wb") as f:
        shutil.copyfileobj(response, f)
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    if digest != SDL_SHA256:
        archive.unlink()
        raise SystemExit(f"{SDL_URL}: SHA-256 {digest}, not the pinned {SDL_SHA256}")
    with zipfile.ZipFile(archive) as z:
        z.extractall(THIRD_PARTY)
    archive.unlink()


# The runtime of instrumented builds (-fprofile-generate), which LLVM for
# Windows ships only for x86-64: its C sources, from the LLVM release of the
# compiler that uses them, built for the 32-bit game.
PROFILE_RUNTIME_SOURCES = [
    "InstrProfiling.c", "InstrProfilingBuffer.c", "InstrProfilingFile.c", "InstrProfilingInternal.c",
    "InstrProfilingMerge.c", "InstrProfilingMergeFile.c", "InstrProfilingNameVar.c",
    "InstrProfilingPlatformWindows.c", "InstrProfilingUtil.c", "InstrProfilingValue.c",
    "InstrProfilingVersionVar.c", "InstrProfilingWriter.c", "WindowsMMap.c",
]
PROFILE_RUNTIME_HEADERS = [
    "lib/profile/InstrProfiling.h", "lib/profile/InstrProfilingInternal.h", "lib/profile/InstrProfilingPort.h",
    "lib/profile/InstrProfilingUtil.h", "lib/profile/WindowsMMap.h", "include/profile/InstrProfData.inc",
    "include/profile/instr_prof_interface.h", "include/profile/MIBEntryDef.inc", "include/profile/MemProfData.inc",
]


def clang_release(cc: str) -> Optional[str]:
    """the release (22.1.0) of the clang named cc, or None"""
    try:
        output = subprocess.run([cc, "--version"], capture_output=True, text=True, check=False).stdout
    except OSError:
        return None
    match = re.search(r"clang version (\d+\.\d+\.\d+)", output)
    return match.group(1) if match else None


def fetch_profile_runtime(release: str) -> Path:
    """Downloads compiler-rt's profile runtime sources for this release once;
    returns their directory (with lib/profile and include/profile)."""
    root = THIRD_PARTY / f"compiler-rt-profile-{release}"
    files = [f"lib/profile/{name}" for name in PROFILE_RUNTIME_SOURCES] + PROFILE_RUNTIME_HEADERS
    for name in files:
        target = root / name
        if target.is_file():
            continue
        url = f"https://raw.githubusercontent.com/llvm/llvm-project/llvmorg-{release}/compiler-rt/{name}"
        print(f"Downloading {url}")
        target.parent.mkdir(parents=True, exist_ok=True)
        with urllib.request.urlopen(url) as response:
            data = response.read()
        target.write_bytes(data)
    return root


# a C __inline function with external linkage, defined in a .c file
EXPORTED_INLINE = re.compile(
    r"^(?!\s*static\b)[^;{}()\n]*\b(?:__inline|_inline|__forceinline)\b[^;{}()]*?"
    r"\b([A-Za-z_]\w*)\s*\([^;{}]*\)\s*\{",
    re.M,
)
COMMENT = re.compile(r"/\*.*?\*/|//[^\n]*", re.S)


# the header inlines' weak definitions (msvc_comdat.c), never LTO bitcode: in
# a native object each is a COFF weak external, which a unit's COMDAT copy
# overrides; lld-link reads a weak definition in bitcode as an outright one,
# so a unit that kept a COMDAT copy of the same function (h2_cinematics.c's
# valid_real_vector3d_axes2) failed the release link as a duplicate
MSVC_COMDAT_SOURCE = "port/linux/game/msvc_comdat.c"


def inline_export_wrapper(source: Path, build: Path = BUILD) -> Path:
    """MSVC emits a C __inline function with external linkage wherever a
    call to it is not inlined, and other units may call it through a
    prototype; clang can inline every call in the defining unit, leaving no
    copy. A unit that defines such a function is compiled through a
    generated wrapper that includes it and takes the functions' addresses,
    which makes clang emit them (as COMDATs). Returns the file to compile."""
    # (the decomp's units: the manifest's game set)
    entry = manifest().entry(source)
    if source.suffix != ".c" or entry is None or entry.set != "game":
        return source
    names = EXPORTED_INLINE.findall(COMMENT.sub("", source.read_text(encoding="utf-8", errors="replace")))
    if not names:
        return source
    wrapper = build / "inline_exports" / source
    text = (
        "/* generated by tools/windows_build.py: see inline_export_wrapper */\n"
        f'#include "{source.resolve().as_posix()}"\n'
        "static void *const halo_windows_inline_exports[] __attribute__((used)) = {\n"
        + "".join(f"\t(void *){name},\n" for name in names)
        + "};\n"
    )
    wrapper.parent.mkdir(parents=True, exist_ok=True)
    if not wrapper.is_file() or wrapper.read_text(encoding="utf-8") != text:
        wrapper.write_text(text, encoding="utf-8")
    return wrapper


def generate_windows_build(n: Writer, sln: Any) -> None:
    if sys.platform != "win32" or not PORT_CONFIG.is_file():
        return
    try:
        fetch_sdl()
    except OSError as error:
        print(f"Windows build disabled: cannot fetch SDL3 ({error})", file=sys.stderr)
        return
    for target in (WINDOWS32, WINDOWS64, WINDOWS64_SERVER):
        generate_windows_target(n, sln, target)


def generate_windows_target(n: Writer, sln: Any, target: WindowsTarget) -> None:
    """one Windows build's rules: ``ninja windows`` or ``ninja windows64``"""
    linux_config: Dict[str, Any] = json.loads((LINUX_DIR / "port.json").read_text(encoding="utf-8"))
    config = _load_config()

    # (the server always has the game list and the dedicated server's
    # director, as tools/server_build.py's)
    if target.server:
        sln = SimpleNamespace(**vars(sln))
        sln.game_browser = True
    prefix = target.name
    label = prefix.upper()
    build = target.build
    tags_header = build / "halo_msvc_tags.h"
    obj_dir = build / "obj"
    output = build / (f"{SERVER_OUTPUT_NAME}.exe" if target.server else "chupathingy.exe")
    sdl_dll = build / "SDL3.dll"
    sdl_lib = SDL_DIR / "lib" / target.sdl_arch
    cc = getattr(sln, "windows_cc", None) or "clang"
    rc = getattr(sln, "windows_rc", None) or "llvm-rc"
    prefix_header = PORT_DIR / "include" / "halo_windows_prefix.h"
    crt_include = PORT_DIR / "include" / "crt"
    posix_include = PORT_DIR / "include" / "posix"
    excluded = set(lp64_excluded()) if target.lp64_exclusions else set()
    if target.server:
        excluded |= SERVER_EXCLUDED

    n.comment(target.comment)
    n.variable(f"{prefix}_cc", cc)
    # MSVC gives struct tags first named in a prototype file scope; clang
    # does not (the Linux build's generator also writes these declarations)
    n.rule(
        name=f"{prefix}_msvc_tags",
        command="$python tools/linux_msvc_semantics.py --output $out --tags source",
        description=f"{label} MSVC TAGS $out",
        restat=True,
    )
    game_headers = sorted(p for p in Path("source").rglob("*") if p.suffix in (".c", ".h"))
    n.build(outputs=tags_header, rule=f"{prefix}_msvc_tags",
            implicit=[Path("tools/linux_msvc_semantics.py"), *game_headers])
    n.rule(
        name=f"{prefix}_cc",
        command=f"{compile_launcher(sln)}${prefix}_cc -MMD -MF $out.d $cflags -c $in -o $out",
        description=f"{label} CC $out",
        depfile="$out.d",
        deps="gcc",
    )
    n.rule(
        name=f"{prefix}_link",
        command=f"${prefix}_cc $ldflags -o $out --rsp-quoting=windows @$out.rsp $libs",
        description=f"{label} LINK $out",
        rspfile="$out.rsp",
        rspfile_content="$in_newline",
    )
    # the executable's icon and version information (port/windows/halo.rc),
    # compiled by LLVM's resource compiler and linked in as a .res
    resource = build / "halo.res"
    resource_header = build / "halo_version.h"
    numbers, text = resource_version()
    resource_header.parent.mkdir(parents=True, exist_ok=True)
    header_text = f'#define HALO_RC_VERSION_NUMBERS {numbers}\n#define HALO_RC_VERSION_STRING "{text}"\n'
    # (configure.py --vita-setup-tool: Warthog Vita Setup's icon and names in its executable, halo.rc)
    if getattr(sln, "vita_setup_tool", False):
        header_text += "#define HALO_VITA_SETUP_TOOL 1\n"
    if not resource_header.is_file() or resource_header.read_text(encoding="utf-8") != header_text:
        resource_header.write_text(header_text, encoding="utf-8")
    n.variable(f"{prefix}_rc", rc)
    n.rule(
        name=f"{prefix}_rc",
        command=f"${prefix}_rc /nologo /I {build} /I {PORT_DIR} /FO $out $in",
        description=f"{label} RC $out",
    )
    n.build(outputs=resource, rule=f"{prefix}_rc", inputs=PORT_DIR / "halo.rc",
            implicit=[PORT_DIR / "halo.ico", PORT_DIR / "warthog_vita_setup.ico", PORT_DIR / "chupathingy.manifest",
                      resource_header])
    n.rule(
        name=f"{prefix}_copy",
        command="$python -c \"import shutil,sys; shutil.copyfile(sys.argv[1], sys.argv[2])\" $in $out",
        description=f"{label} COPY $out",
    )

    # the high-res HUD's textures (port/assets/hud; port/linux/src/hud_hires.c)
    embedded_assets = (hud_assets_build(n, prefix, build / "generated" / "hud_hires_assets.c")
                       + ui_fonts_build(n, prefix, build / "generated" / "ui_fonts.c", sln))
    # the server's: its web admin page's files (tools/embed_webui.py)
    server_native_sources: List[Path] = []
    if target.server:
        server_native_sources = [
            # (glibc's backtrace, for musl, and the POSIX terminal's line
            # editing: not Windows')
            *(source for source in SERVER_NATIVE_SOURCES if source.name not in ("backtrace.c", "server_terminal.c")),
            *SERVER_WINDOWS_SOURCES,
            *webui_build(n, prefix, build / "generated" / "webui_assets.c"),
        ]

    # (the game browser, the game list and dedicated servers, as every
    # desktop build has them: HALO_GAME_BROWSER, configure.py; a debug build
    # checks its stack frames (/GS), and stops at the first one overrun, as
    # at the first failed assertion; a release build does not, so that an
    # overrun nobody has met cannot end a game)
    # the ragdolls' Jolt Physics (linux_build.py, JOLT_DIR): the game's, not
    # the dedicated server's, unless configure.py --without-ragdolls
    use_jolt = not target.server and getattr(sln, "with_ragdolls", True)
    use_halo2 = target is WINDOWS64 and getattr(sln, "halo2", False)
    abi = " ".join(target.abi_flags + [march_flag(sln)] + (["-DHALO_RELEASE"] if getattr(sln, "port_release", False)
                                                           else ["-fstack-protector-strong"])
                   + game_browser_defines(sln) + (["-DHALO_JOLT"] if use_jolt else [])
                   # (Halo 2 mode: configure.py --halo2, the 64-bit game only)
                   + (HALO2_DEFINES if use_halo2 else [])
                   # configure.py --window-rebase: the 32-bit build's memory
                   # window wherever it fits (port/linux/src/xbox_memory.c),
                   # as Chupathingy32 ships it, since 32-bit Windows keeps
                   # 0x80000000 up for itself (source/cseries/xbox_address.h)
                   + (["-DHALO_WINDOW_REBASE"] if target is WINDOWS32 and getattr(sln, "window_rebase", False)
                      else []))
    sdl_include = SDL_DIR / "include"
    # the movies' FFmpeg (port/linux/src/bink_ffmpeg.c), static, built with
    # the same clang for the same target (tools/ffmpeg_build.py); with
    # configure.py --without-ffmpeg, bink_null.c's stubs skip the movies
    ffmpeg_cflags: List[str] = []
    ffmpeg_libs: List[str] = []
    ffmpeg_inputs: List[Path] = []
    # (the server plays no movies: bink_null.c's stubs)
    if getattr(sln, "with_ffmpeg", True) and not target.server:
        ffmpeg_cflags, ffmpeg_libs, ffmpeg_stamp, ffmpeg_archives = ffmpeg_build(
            n, prefix, build / "ffmpeg", cc, target.ffmpeg_os, target.ffmpeg_arch,
            [f"--target={target.triple}"], group=False)
        ffmpeg_inputs = [ffmpeg_stamp, *ffmpeg_archives]
    # the bgfx renderer (tools/bgfx_build.py): its libraries, and the define
    # and headers of the platform units (d3d8_gl.c, sdl_platform.c)
    use_bgfx = target.bgfx and not target.server and bgfx_available(sln)
    bgfx_libraries = bgfx_build(n, BgfxTarget(
        name=prefix, platform="windows", cc=f"{compile_launcher(sln)}{cc}",
        target_flags=[f"--target={target.triple}", "-gcodeview", march_flag(sln)],
        build_dir=build / "bgfx", archive_command="llvm-ar rcs $out $in",
    )) if use_bgfx else []
    bgfx_cflags = " ".join(bgfx_include_flags()) if use_bgfx else ""
    # (the server links no SDL: port/common/server/host/sdl_headless.c has the few
    # functions it calls)
    libs = " ".join(
        ([] if target.server else [_quote(sdl_lib / "SDL3.lib")])
        + [str(library) for library in bgfx_libraries]
        # (bgfx's OpenGL renderer sets the window's pixel format and swaps
        # its buffers with GDI's functions)
        + (["-lgdi32"] if use_bgfx else [])
        + ffmpeg_libs
        + [f"-l{lib}" for lib in config.get("libraries", [])]
    )
    # (the linker's map beside the program, chupathingy.map: its functions'
    # addresses, kept with the symbols, tools/ci_build.py)
    base_ldflags = list(target.ldflags) + ["-Wl,/MAP"]
    if getattr(sln, "port_release", False) and not target.server:
        # no console window (the port's log goes to halo.log instead,
        # win32_posix.c): under Wine (Proton, gamescope) the console window
        # can hide the game's window
        base_ldflags += ["-Wl,/SUBSYSTEM:WINDOWS", "-Wl,/ENTRY:mainCRTStartup"]
    else:
        base_ldflags += ["-Wl,/SUBSYSTEM:CONSOLE"]

    def emit(obj_dir: Path, output: Path, extra_cflags: List[str], extra_ldflags: List[str],
             extra_objects: List[Path], implicit_inputs: List[Path]) -> None:
        """the objects and the executable, with the given extra flags"""
        extra = " ".join(extra_cflags)
        objects: List[Path] = []

        def add_object(source: Path, cflags: str, waits_for: Sequence[Path] = ()) -> None:
            obj = obj_dir / source.with_suffix(".o")
            objects.append(obj)
            compiled = inline_export_wrapper(source, build)
            unit_extra = extra
            if source.as_posix() == MSVC_COMDAT_SOURCE:
                unit_extra = " ".join(flag for flag in extra_cflags if not flag.startswith("-flto"))
            n.build(
                outputs=obj,
                rule=f"{prefix}_cc",
                inputs=compiled,
                implicit=[*xdk_headers(), prefix_header, tags_header, source, *implicit_inputs, *waits_for],
                variables={"cflags": f"{cflags} {unit_extra}"},
            )

        game_cflags = " ".join([
            abi,
            " ".join(target.game_flags),
            f"-include {prefix_header}",
            f"-include {tags_header}",
            f"-I{crt_include}",
            f"-I{PORT_DIR / 'include'}",
            # the port's headers the game's units include (halo_keyboard.h,
            # halo_menus.h), but not the Linux build's C runtime wrappers
            # next to them, which no game unit includes in quotes
            f"-iquote {LINUX_DIR / 'include'}",
            # the headers of the port's own game units (port/linux/game), for
            # the game sources that call them
            f"-iquote {Path(linux_config['game_sources'])}",
            # (Halo 2 mode's headers, which the game's units include with it)
            *([f"-iquote {HALO2_DIR}"] if use_halo2 else []),
            game_defines_and_includes(linux_config),
            # the Xbox SDK declarations (port/include/xdk) come before the
            # Windows SDK, which has headers of the same names
            f"-I{XDK_INCLUDE}",
        ])
        for source in game_sources(linux_config):
            if source.as_posix() not in excluded:
                add_object(source, game_cflags)
        modules = manifest()
        for source in modules.units("port-game"):
            if modules.has(source, "pthreads"):
                # (the bots' path searches on a thread of their own: the
                # pthreads the platform layer has, win32_posix.c)
                add_object(source, f"{game_cflags} -I{posix_include}")
            else:
                add_object(source, game_cflags)
        # Halo 2 mode's units (port/linux/game/halo2), as the LP64 builds
        # compile them (tools/lp64_build.py), with the platform layer's
        # pthreads and mman; Windows' long is 32 bits wide already; FFmpeg's
        # define and headers: Halo 3's sounds are XMA2, decoded by the movies'
        # FFmpeg (h3_sound.c)
        if use_halo2:
            for source in halo2_sources():
                add_object(source, f"{game_cflags} -I{posix_include} -DHALO2_UNIT {' '.join(HALO2_WMA_FLAGS)} "
                           f"-iquote {HALO2_DIR} -include {HALO2_PORT_HEADER} " + " ".join(ffmpeg_cflags),
                           ffmpeg_inputs)
            add_object(WMA_DIR / "wma_decoder.c", f"{abi} -std=gnu11 -O2 -w")
            # (fsb_celt.c's pthread_once: the platform layer's)
            for source in celt_sources():
                add_object(source, " ".join([abi, f"-I{posix_include}", *CELT_FLAGS]))
        # the dedicated server's director, with the game browser (port/linux/host)
        if getattr(sln, "game_browser", False):
            for source in director_sources():
                add_object(source, game_cflags)

        linux_platform = Path(linux_config["platform_sources"])
        platform_cflags = " ".join([
            abi,
            " ".join(target.platform_flags),
            f"-include {prefix_header}",
            f"-I{posix_include}",
            f"-I{crt_include}",
            f"-I{linux_platform}",
            f"-I{PORT_DIR / 'include'}",
            f"-I{TOML_DIR}",
            f"-I{EXPAT_DIR}",
            f"-I{KCP_DIR}",
            f"-I{QRCODEGEN_DIR}",
            f"-I{MONOCYPHER_DIR}",
            f"-I{ZLIB_DIR}",
            f"-I{ZSTD_DIR / 'lib'}",
            f"-I{OPUS_DIR / 'include'}",
            # halo_linux_winsock_names.h, but not the Linux build's C runtime
            # wrappers next to it
            f"-iquote {LINUX_DIR / 'include'}",
            "-Isource -Isource/cseries",
            f"-I{_quote(sdl_include)}",
            f"-I{XDK_INCLUDE}",
            bgfx_cflags,
        ])
        win32_cflags = " ".join([
            abi,
            " ".join(target.win32_flags),
            f"-I{posix_include}",
            f"-I{linux_platform}",
            f"-I{_quote(sdl_include)}",
        ])
        replaced = set(config.get("replaced_platform_sources", []))
        # (the platform layer: the manifest's platform set, but what this
        # port replaces, each unit as its tags say)
        for source in modules.units("platform"):
            if source.name in replaced or source.as_posix() in excluded:
                continue
            if modules.has(source, "version"):
                add_object(source, f"{platform_cflags} {updater_defines(getattr(sln, 'port_release', False))}")
            elif modules.has(source, "windows-headers") and modules.has(source, "tls"):
                # (the game list's requests: on Winsock, with Mbed TLS, as
                # on Linux)
                add_object(source, f"{win32_cflags} -I{MBEDTLS_DIR / 'include'}")
            elif modules.has(source, "steam-bridge") and getattr(sln, "game_browser", False):
                # (the built-in Steam download, with the game list's TLS: below)
                add_object(source, f"{platform_cflags} -DHALO_STEAM_CONTENT")
            elif modules.has(source, "windows-headers"):
                # (MCC map pictures read from disk: Windows' own headers,
                # without the game's prefix, as posix_browser.c)
                add_object(source, win32_cflags)
            elif modules.has(source, "movies"):
                add_object(source, " ".join([platform_cflags, *ffmpeg_cflags]), ffmpeg_inputs)
            elif modules.has(source, "stb"):
                # (the overlay's fonts: stb_truetype; their data, tools/embed_assets.py --fonts)
                add_object(source, f"{platform_cflags} -I{STB_DIR}")
            else:
                add_object(source, platform_cflags)
        # the game list's TLS (port/third_party/mbedtls; posix_browser.c), on
        # Winsock
        if getattr(sln, "game_browser", False):
            for source in sorted((MBEDTLS_DIR / "library").glob("*.c")):
                add_object(source, " ".join([abi, *WIN32_FLAGS, f"-I{MBEDTLS_DIR / 'include'}",
                                             f"-I{MBEDTLS_DIR / 'library'}", "-D_CRT_SECURE_NO_WARNINGS", "-w"]))
        # the Steam content client (port/linux/src/steam_content;
        # steam_bridge_pipe.c), on Winsock with that Mbed TLS, and the LZMA
        # SDK's decoder
        if getattr(sln, "game_browser", False):
            steam_content_flags = " ".join([win32_cflags, f"-I{MBEDTLS_DIR / 'include'}", f"-I{ZLIB_DIR}",
                                            f"-I{ZSTD_DIR / 'lib'}", f"-I{LZMA_DIR}", *ZLIB_DEFINES,
                                            "-D_CRT_SECURE_NO_WARNINGS", "-D_CRT_NONSTDC_NO_WARNINGS"])
            for source in modules.units("steam-content"):
                add_object(source, steam_content_flags)
            add_object(LZMA_DIR / "LzmaDec.c", " ".join([abi, *WIN32_FLAGS, "-w"]))
        miniupnpc_include = f"-I{MINIUPNPC_DIR / 'include'} -DMINIUPNP_STATICLIB"
        # (the port's own: the manifest's windows set; win32, Windows' own
        # headers without the game's prefix)
        for source in modules.units("windows"):
            if modules.has(source, "upnp"):
                add_object(source, f"{win32_cflags} {miniupnpc_include}")
            else:
                add_object(source, win32_cflags if modules.has(source, "win32") else platform_cflags)
        # internet play's UPnP (port/third_party/miniupnpc), on Winsock, as
        # its own build has it
        for source in miniupnpc_sources():
            add_object(source, " ".join([abi, *WIN32_FLAGS, miniupnpc_include, f"-I{MINIUPNPC_DIR / 'src'}",
                                         "-D_CRT_SECURE_NO_WARNINGS", "-D_WINSOCK_DEPRECATED_NO_WARNINGS", "-w"]))
        for source in embedded_assets:
            add_object(source, platform_cflags)
        # the dedicated server's platform units (server_platform.c and
        # server_input.c, with the platform layer's ABI), and the console,
        # control API, web admin page and the rest with Windows' (as
        # tools/server_build.py's, with the host's)
        if target.server:
            for source in SERVER_PLATFORM_SOURCES:
                add_object(source, f"{platform_cflags} {updater_defines(getattr(sln, 'port_release', False))}")
            server_host_cflags = " ".join([
                win32_cflags, "-Wno-unused-function", "-Wno-unused-variable", "-Wno-missing-braces",
                f"-I{MONOCYPHER_DIR}", f"-I{MBEDTLS_DIR / 'include'}", f"-I{QRCODEGEN_DIR}",
            ])
            for source in server_native_sources:
                add_object(source, server_host_cflags)
        # the settings file's parser (port/third_party/tomlc17), with the
        # platform layer's ABI and nothing else
        add_object(TOML_DIR / "tomlc17.c", " ".join([abi, "-std=gnu11", "-w"]))
        # the menus' XML parser (port/third_party/expat; menu_files.c), with
        # its hash salt from rand_s
        for name in EXPAT_SOURCES:
            add_object(EXPAT_DIR / name, " ".join([abi, "-std=gnu11", f"-I{EXPAT_DIR}", "-w"]))
        # internet play's reliable streams (port/third_party/kcp; p2p.c)
        add_object(KCP_DIR / "ikcp.c", " ".join([abi, "-std=gnu11", "-w"]))
        # mods' Lua scripts' Lua (port/third_party/lua; lua_scripting.c):
        # the game's, and the dedicated server's (lua_sapp.c)
        if "-DHALO_LUA" in target.abi_flags:
            for source in lua_sources():
                add_object(source, " ".join([abi, "-std=gnu11", f"-I{LUA_DIR}", "-w"]))
        # Link Profile's QR code (port/third_party/qrcodegen; browser.c)
        add_object(QRCODEGEN_DIR / "qrcodegen.c", " ".join([abi, "-std=gnu11", "-w"]))
        # internet play's signatures, for public games' listings
        # (port/third_party/monocypher; p2p_crypto.c)
        for name in ("monocypher.c", "monocypher-ed25519.c"):
            add_object(MONOCYPHER_DIR / name, " ".join([abi, "-std=gnu11", "-w"]))
        # the port's zlib
        for name in ZLIB_SOURCES:
            add_object(ZLIB_DIR / name, " ".join([abi, "-std=gnu11", *ZLIB_DEFINES, "-w"]))
        # Zstandard's decoder, for compressed Halo PC maps (map_compressed.c)
        for name in ZSTD_SOURCES:
            add_object(ZSTD_DIR / name, " ".join([abi, "-std=gnu11", *ZSTD_DEFINES, "-w"]))
        # voice chat's codec (port/third_party/opus; voice.c): not in the
        # dedicated server, which relays voice without decoding it
        if VOICE_SOURCE not in excluded:
            for source in opus_sources():
                add_object(source, opus_cflags(abi))
        # the game's sin, pow and the rest, the same on every port
        # (port/include/halo_math.h)
        for source in musl_math_sources():
            add_object(source, musl_math_cflags(abi))
        # the ragdolls' Jolt Physics and its C face, C++ with the C runtime's
        # own C++ library (no exceptions, as bgfx's)
        if use_jolt:
            jolt_flags = " ".join([f"--target={target.triple}", march_flag(sln), "-gcodeview", "-D_HAS_EXCEPTIONS=0",
                                   "-D_CRT_SECURE_NO_WARNINGS", *(flag for flag in JOLT_CXX_FLAGS
                                                                  if not flag.startswith("-D_GLIBCXX")),
                                   *JOLT_DEFINES, *(HALO2_DEFINES if use_halo2 else []), *JOLT_INCLUDES])
            # (and Halo 2 mode's own physics world, linux_build.jolt_sources)
            for source in jolt_sources(use_halo2):
                add_object(source, jolt_flags)

        n.build(
            outputs=output,
            rule=f"{prefix}_link",
            inputs=objects + extra_objects + [resource],
            implicit=[*ffmpeg_inputs, *bgfx_libraries],
            variables={"ldflags": " ".join(base_ldflags + extra_ldflags), "libs": libs},
        )

    # Profile-guided optimisation: with the committed Windows profile (or
    # the Linux one, which matches most of the game), or with --pgo=train
    # one that an instrumented build records while playing
    # (tools/pgo_train.py). A profile is trained once: code changed since
    # simply goes without, and deleting it trains a new one.
    profile = pgo_profile(sln, WINDOWS_PROFILE, [LINUX_PROFILE], cc) if target.pgo else None
    if pgo_mode(sln) == "train" and profile == WINDOWS_PROFILE:
        release = clang_release(cc)
        if not release:
            sys.exit(f"cannot tell the release of {cc}, whose profile runtime the instrumented build needs")
        runtime = fetch_profile_runtime(release)
        runtime_cflags = " ".join([
            "--target=i686-pc-windows-msvc", OPTIMISATION, "-g", "-gcodeview", "-w",
            "-D_CRT_SECURE_NO_WARNINGS", "-DCOMPILER_RT_HAS_ATOMICS=1",
            f"-I{_quote(runtime / 'include')}", f"-I{_quote(runtime / 'lib' / 'profile')}",
        ])
        generate_dir = BUILD / "pgo-generate"
        runtime_objects: List[Path] = []
        for name in PROFILE_RUNTIME_SOURCES:
            obj = generate_dir / "profile_runtime" / name.replace(".c", ".o")
            n.build(outputs=obj, rule="windows_cc", inputs=runtime / "lib" / "profile" / name,
                    variables={"cflags": runtime_cflags})
            runtime_objects.append(obj)
        # the runtime's start-up, which LLVM writes in C++
        obj = generate_dir / "profile_runtime" / "halo_profile_runtime.o"
        n.build(outputs=obj, rule="windows_cc", inputs=manifest().find("halo_profile_runtime.c"),
                variables={"cflags": runtime_cflags})
        runtime_objects.append(obj)
        instrumented = generate_dir / "chupathingy.exe"
        instrumented_dll = generate_dir / "SDL3.dll"
        # instrumented objects ask for LLVM's own runtime library, which
        # these objects replace
        emit(generate_dir / "obj", instrumented, ["-fprofile-generate"],
             ["-Wl,/NODEFAULTLIB:clang_rt.profile.lib"], runtime_objects, [])
        n.build(outputs=instrumented_dll, rule="windows_copy", inputs=SDL_DIR / "lib" / "x86" / "SDL3.dll")
        n.rule(
            name="windows_pgo_train",
            command="$python tools/pgo_train.py --binary $binary --work $work --output $out",
            description="WINDOWS PGO TRAINING: playing levels in the instrumented build",
            pool="console",
        )
        n.build(
            outputs=profile,
            rule="windows_pgo_train",
            order_only=[instrumented, instrumented_dll],
            variables={"binary": str(instrumented), "work": str(sln.build_dir / "pgo" / "windows")},
        )

    # link-time optimisation (configure.py --lto)
    lto = lto_mode(sln)
    lto_cflags = [] if lto == "off" else ["-flto=thin" if lto == "thin" else "-flto=full"]
    emit(obj_dir, output, lto_cflags + profile_use_flags(profile),
         lto_cflags + [OPTIMISATION] if lto_cflags else [], [], [profile] if profile else [])
    if target.server:
        n.build(outputs=prefix, rule="phony", inputs=[output])
        n.newline()
        return
    n.build(outputs=sdl_dll, rule=f"{prefix}_copy", inputs=sdl_lib / "SDL3.dll")
    # internet play's MQTT brokers, a file beside the game (network.brokers_file)
    brokers = build / "brokers.txt"
    n.build(outputs=brokers, rule=f"{prefix}_copy", inputs=Path("port/assets/network/brokers.txt"))
    n.build(outputs=prefix, rule="phony", inputs=[output, sdl_dll, brokers])
    n.newline()
