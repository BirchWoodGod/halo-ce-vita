"""Ninja rules shared by the native 64-bit builds (``ninja macos``,
``ninja linux64``) and the 64-bit dedicated servers (``ninja server-x64``,
``ninja server-arm64``).

The game and most of the platform layer are the Linux build's
(tools/linux_build.py, port/linux); the 64-bit builds compile them as native
64-bit code, which the 32-bit builds never are. Two things make that work
without changing what the other builds compile:

  - HALO_64BIT selects the game's 64-bit code paths: pointers inside Xbox
    data are 32-bit Xbox addresses (source/cseries/xbox_address.h) into a
    4 GB region the platform layer reserves (port/linux/src/xbox_memory.c).
  - the sources compiled with the Xbox's ABI are compiled from a copy in
    which `long` is spelled `int` (tools/lp64_rewrite.py): MSVC's `long` is
    32 bits, an LP64 host's is 64.

What differs between the hosts (the target, the C library's feature macros,
the libraries and the host's own units) is an Lp64Host; the rest is here.
See port/macos/README.md.
"""

import json
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any, Dict, List, Sequence, Set

from .linux_build import (
    CUSTOM_EDITION_DEFINES,
    MODS_DEFINES,
    EXPAT_DIR,
    EXPAT_SOURCES,
    GAME_FLAGS as LINUX_GAME_FLAGS,
    KCP_DIR,
    LUA_DEFINES,
    LUA_DIR,
    LUA_INCLUDE,
    jolt_cflags,
    jolt_sources,
    HALO2_DEFINES,
    HALO2_DIR,
    HALO2_PORT_HEADER,
    HALO2_WMA_FLAGS,
    WMA_DIR,
    CELT_FLAGS,
    celt_sources,
    halo2_sources,
    LZMA_DIR,
    MBEDTLS_DIR,
    MINIUPNPC_DEFINES,
    MINIUPNPC_DIR,
    MONOCYPHER_DIR,
    MUSL_MATH_DIR,
    OPTIMISATION,
    OPUS_DEFINES,
    OPUS_DIR,
    PLATFORM_FLAGS as LINUX_PLATFORM_FLAGS,
    QRCODEGEN_DIR,
    STB_DIR,
    VULKAN_HEADERS_DIR,
    TOML_DIR,
    VOICE_SOURCE,
    XDK_INCLUDE,
    ZLIB_DEFINES,
    ZLIB_DIR,
    ZLIB_SOURCES,
    COMPRESSED_MAP_DEFINES,
    ZSTD_DEFINES,
    ZSTD_DIR,
    ZSTD_SOURCES,
    _quote,
    compile_launcher,
    game_sources,
    lua_sources,
    game_browser_defines,
    miniupnpc_sources,
    musl_math_sources,
    opus_sources,
    updater_defines,
)
from .host_sources import HOST_DIR, director_sources
from .modules import configure_inputs as modules_configure_inputs, manifest
from .ninja_syntax import Writer

LINUX_PORT_DIR = Path("port/linux")
LINUX_PORT_CONFIG = LINUX_PORT_DIR / "port.json"
# the modules' own folders (port/common/<module>/{game,host,include}), where
# files move out of port/linux
COMMON_DIR = Path("port/common")

# The Xbox ABI the sources were written against, as far as a 64-bit host can
# reproduce it (compare linux_build.LINUX_ABI_FLAGS): 16-bit wchar_t, MSVC's
# extensions, tentative definitions shared between units, no optimisations
# that assume the absence of UB MSVC tolerated, and the floating point
# results of the other ports (no fused multiply-adds).
LP64_ABI_FLAGS = [
    "-fms-extensions",
    "-fshort-wchar",
    "-fcommon",
    "-fno-strict-aliasing",
    "-fwrapv",
    "-fno-delete-null-pointer-checks",
    "-fno-omit-frame-pointer",
    "-ffp-contract=off",
    "-DHALO_64BIT",
    # Halo PC's Custom Edition maps (linux_build.py, CUSTOM_EDITION_DEFINES)
    *CUSTOM_EDITION_DEFINES,
    *MODS_DEFINES,
    # the C library's checked printf macros collide with the MSVC names
    "-D_FORTIFY_SOURCE=0",
    OPTIMISATION,
    "-g",
    *(f"-fno-builtin-{name}" for name in (
        "wcslen", "wcsnlen", "wcschr", "wcsrchr", "wcscmp", "wcsncmp", "wcscpy",
        "wcsncpy", "wcscat", "wcsncat", "wmemchr", "wmemcmp", "wmemcpy",
        "wmemmove", "wmemset",
    )),
]


def lp64_game_flags(host_flags: List[str]) -> List[str]:
    """The Linux build's game flags, with the conversions that truncate a
    64-bit pointer made errors: each is a place that still treats an Xbox
    address as a pointer or the reverse. host_flags restrict the host's C
    library to ISO C, as __STRICT_ANSI__ (in the Linux flags) does glibc."""
    return [
        *(flag for flag in LINUX_GAME_FLAGS if flag not in ("-w", "-Wno-error=int-conversion",
                                                           "-Wno-error=implicit-function-declaration")),
        *host_flags,
        "-ferror-limit=0",
        # -w would also hide the errors below
        "-Wno-everything",
        "-Werror=int-to-pointer-cast",
        "-Werror=pointer-to-int-cast",
        "-Werror=void-pointer-to-int-cast",
        "-Werror=int-conversion",
        "-Werror=pointer-integer-compare",
        # an undeclared function returns int, truncating a returned pointer
        "-Werror=implicit-function-declaration",
        "-Werror=format",
    ]


LP64_PLATFORM_FLAGS = [
    *LINUX_PLATFORM_FLAGS,
    "-Werror=incompatible-pointer-types",
    "-Werror=int-to-pointer-cast",
    "-Werror=pointer-to-int-cast",
    "-Werror=void-pointer-to-int-cast",
    "-Werror=int-conversion",
    "-Werror=format",
]


@dataclass
class Lp64Host:
    """What one 64-bit build compiles differently."""
    # the build's name: its folder in build/, its rules' prefix
    name: str
    # the target (and instruction set) of every unit
    target_flags: List[str]
    # lp64_game_flags(...)
    game_flags: List[str]
    # the posix_*.c units', with the host's own ABI and no rewrite (their
    # boundary types are posix.h's), after target_flags
    posix_flags: List[str]
    # where the host's libraries' headers are (SDL3), or ""
    host_include: str = ""
    # the third-party libraries' extra flags (mbedtls, miniupnpc)
    third_party_flags: List[str] = field(default_factory=list)
    # sources left out ("path/to/file.c")
    excluded: Set[str] = field(default_factory=set)
    # the host's own platform units, with posix_flags
    host_sources: List[Path] = field(default_factory=list)
    # the platform units' extra flags, ahead of halo_linux_prefix.h (the
    # host's own force-included headers: port/unix)
    platform_flags: List[str] = field(default_factory=list)
    # more platform units with the Xbox's ABI, rewritten and built as
    # port/linux/src's (the dedicated server's: tools/server_build.py)
    platform_sources: List[Path] = field(default_factory=list)
    # the movies' FFmpeg (linux_build.ffmpeg_build): its define and headers, for
    # the movies' units (port/linux/src/bink_ffmpeg.c and bink_null.c), or none
    # for the stubs
    ffmpeg_cflags: List[str] = field(default_factory=list)
    # Halo PC maps compressed with Chimera's chimera-compress, and zstd
    # (linux_build.py, COMPRESSED_MAP_DEFINES): the desktop builds'
    compressed_maps: bool = False
    # mods' Lua scripts (linux_build.py, LUA_DEFINES): the desktop builds'
    lua: bool = False
    # the ragdolls' Jolt Physics (linux_build.py, JOLT_DIR): the desktop
    # builds'; the build links its C++ library
    jolt: bool = False
    # more units that see the game as its own sources do, as the manifest's
    # port-game set (a dedicated server's module: tools/server_build.py), and
    # their own flags (its folders' includes)
    game_unit_sources: List[Path] = field(default_factory=list)
    game_unit_flags: List[str] = field(default_factory=list)
    # Halo 2 mode (linux_build.py, HALO2_DIR): only with configure.py --halo2
    halo2: bool = False


@dataclass
class Lp64Unit:
    source: Path
    cflags: str
    # a unit with the host's ABI (and a 32-bit wchar_t): never optimised
    # together with the others at link time
    native: bool = False


def load_json(path: Path) -> Dict[str, Any]:
    with open(path, "r", encoding="utf-8") as f:
        return json.load(f)


def lp64_excluded() -> List[str]:
    """the sources every 64-bit build leaves out: the manifest's no-lp64
    tag (port.json's "lp64", which tools/modules.py check holds it to)"""
    return [path.as_posix() for path in manifest().tagged("no-lp64")]


def lp64_configure_inputs() -> List[Path]:
    """Files whose change must re-run configure.py (with the build's own)."""
    return [Path(__file__), LINUX_PORT_CONFIG, LINUX_PORT_DIR / "src", LINUX_PORT_DIR / "game",
            *sorted(path for path in COMMON_DIR.glob("*/*") if path.is_dir()), *modules_configure_inputs()]


def rewritten_inputs(extra_roots: Sequence[Path] = ()) -> List[Path]:
    """Every file compiled or included with the Xbox's ABI: the rewrite's
    inputs. Headers come along whole, so that includes relative to the
    including file find the rewritten copies."""
    roots = [Path("source"), LINUX_PORT_DIR / "game", LINUX_PORT_DIR / "src", LINUX_PORT_DIR / "include",
             Path("port/include"), COMMON_DIR, KCP_DIR, TOML_DIR, HOST_DIR, *extra_roots]
    # (but the units the manifest gives the host's ABI, host-abi, as
    # posix_*.c)
    modules = manifest()
    files = []
    for root in roots:
        for path in sorted(root.rglob("*")):
            if not path.is_file() or path.suffix.lower() not in (".c", ".h", ".inl", ".inc"):
                continue
            entry = modules.entry(path)
            if entry is not None and "host-abi" in entry.tags:
                continue
            files.append(path)
    return files


class Lp64Build:
    """One 64-bit build's shared rules: the rewritten sources, the MSVC
    semantics headers and the compile rule (``{name}_cc``)."""

    def __init__(self, n: Writer, sln: Any, name: str, cc: str, extra_roots: Sequence[Path] = ()) -> None:
        self.n = n
        self.sln = sln
        self.name = name
        self.build_dir: Path = sln.build_dir / name
        self.lp64_dir = self.build_dir / "lp64"
        self.semantics_header = self.build_dir / "halo_msvc_semantics.h"
        self.platform_semantics_header = self.build_dir / "platform_msvc_semantics.h"
        label = name.upper()

        n.variable(f"{name}_cc", cc)
        n.rule(
            name=f"{name}_lp64",
            command="$python tools/lp64_rewrite.py --output $out $in",
            description=f"{label} LP64 $in",
            restat=True,
        )
        rewritten = []
        for source in rewritten_inputs(extra_roots):
            n.build(outputs=self.lp64(source), rule=f"{name}_lp64", inputs=source,
                    implicit=[Path("tools/lp64_rewrite.py")])
            rewritten.append(self.lp64(source))
        n.build(outputs=self.build_dir / "lp64.stamp", rule="phony", inputs=rewritten)

        n.rule(
            name=f"{name}_msvc_semantics",
            command="$python tools/linux_msvc_semantics.py --output $out $scan",
            description=f"{label} MSVC SEMANTICS $out",
            restat=True,
        )
        game_headers = sorted(p for p in Path("source").rglob("*") if p.suffix in (".c", ".h"))
        # (the scan reads the original sources: tags and inline names, not types)
        n.build(outputs=self.semantics_header, rule=f"{name}_msvc_semantics",
                implicit=[Path("tools/linux_msvc_semantics.py"), *game_headers, *sorted(XDK_INCLUDE.glob("*.h"))],
                variables={"scan": f"--all-inlines --tags source --inlines source --inlines {XDK_INCLUDE}"})
        n.build(outputs=self.platform_semantics_header, rule=f"{name}_msvc_semantics",
                implicit=[Path("tools/linux_msvc_semantics.py"), *sorted(XDK_INCLUDE.glob("*.h"))],
                variables={"scan": f"--inlines {XDK_INCLUDE}"})

        n.rule(
            name=f"{name}_cc",
            command=f"{compile_launcher(sln)}${name}_cc -MMD -MF $out.d $cflags -c $in -o $out",
            description=f"{label} CC $out",
            depfile="$out.d",
            deps="gcc",
        )

    def lp64(self, path: Path) -> Path:
        """the rewritten copy of path (one outside the game's tree, a server
        module's, under _outside: never beside or over the original)"""
        path = Path(path)
        if path.is_absolute() or (path.parts and path.parts[0] == ".."):
            parts = [part for part in path.parts if part != path.anchor]
            return self.lp64_dir / "_outside" / Path(*["_up" if part == ".." else part for part in parts])
        return self.lp64_dir / path

    def units(self, host: Lp64Host, generated_sources: List[Path]) -> List[Lp64Unit]:
        """every unit of the game for host, in link order"""
        sln = self.sln
        lp64 = self.lp64
        linux_config = load_json(LINUX_PORT_CONFIG)
        excluded = host.excluded
        release = ["-DHALO_RELEASE"] if getattr(sln, "port_release", False) else []
        # (the desktop builds, which have zstd: the Steam content client too,
        # port/linux/src/steam_content, steam_bridge_pipe.c)
        compressed_maps = [*COMPRESSED_MAP_DEFINES, "-DHALO_STEAM_CONTENT"] if host.compressed_maps else []
        lua = [*LUA_DEFINES, LUA_INCLUDE] if host.lua else []
        abi = " ".join([*host.target_flags, *LP64_ABI_FLAGS, *release, *game_browser_defines(sln),
                        *compressed_maps, *lua, *(["-DHALO_JOLT"] if host.jolt else []),
                        *(HALO2_DEFINES if host.halo2 else [])])
        prefix_header = lp64(LINUX_PORT_DIR / "include" / "halo_linux_prefix.h")
        port_include = lp64(LINUX_PORT_DIR / "include")
        xdk = _quote(lp64(XDK_INCLUDE))
        units: List[Lp64Unit] = []

        def add(source: Path, cflags: str, native: bool = False) -> None:
            units.append(Lp64Unit(source, cflags, native))

        game = linux_config["game"]
        defines = " ".join(f"-D{d}" for d in game.get("defines", []))
        # (the rewritten copies first; then the originals, for what is not
        # rewritten, such as port/third_party/stb's)
        includes = " ".join([f"-I{_quote(lp64(Path(d)))}" for d in game.get("include_dirs", [])] +
                            [f"-idirafter {_quote(Path(d))}" for d in game.get("include_dirs", [])])
        game_cflags = " ".join([
            abi, " ".join(host.game_flags),
            f"-include {_quote(prefix_header)}", f"-include {_quote(self.semantics_header)}",
            defines, f"-I{_quote(port_include)}",
            # the headers of the port's own game units (port/linux/game), for
            # the game sources that call them
            f"-iquote {_quote(lp64(Path(linux_config['game_sources'])))}",
            *([f"-iquote {_quote(lp64(HALO2_DIR))}"] if host.halo2 else []),
            includes, f"-idirafter {xdk}",
        ])
        for source in game_sources(linux_config):
            if source.as_posix() not in excluded:
                add(lp64(source), game_cflags)
        # the port's own units that see the game as its sources do (the
        # manifest's port-game set)
        modules = manifest()
        for source in modules.units("port-game"):
            if source.as_posix() not in excluded:
                add(lp64(source), game_cflags)
        for source in host.game_unit_sources:
            add(lp64(source), " ".join([game_cflags, *host.game_unit_flags]))
        # Halo 2 mode's units (port/linux/game/halo2), as port/linux/game's
        if host.halo2:
            for source in halo2_sources():
                # (-iquote the sources' own folder: their includes of
                # ../../../third_party, which the rewritten copy has none of;
                # FFmpeg's define and headers: Halo 3's sounds are XMA2, decoded
                # by the movies' FFmpeg, h3_sound.c)
                add(lp64(source), f"{game_cflags} -DHALO2_UNIT {' '.join(HALO2_WMA_FLAGS)} "
                    f"-iquote {_quote(HALO2_DIR)} -include {_quote(lp64(HALO2_PORT_HEADER))} "
                    + " ".join(host.ffmpeg_cflags))
            add(WMA_DIR / "wma_decoder.c", " ".join([*host.target_flags, "-std=gnu11", "-O2", "-w"]), native=True)
            for source in celt_sources():
                add(source, " ".join([*host.target_flags, *CELT_FLAGS]), native=True)
        # the dedicated server's director, with the game browser (port/linux/host)
        if getattr(sln, "game_browser", False):
            for source in director_sources():
                add(lp64(source), game_cflags)

        platform_dir = Path(linux_config["platform_sources"])
        platform_cflags = " ".join([
            abi, " ".join(LP64_PLATFORM_FLAGS), *([" ".join(host.platform_flags)] if host.platform_flags else []),
            f"-include {_quote(prefix_header)}", f"-include {_quote(self.platform_semantics_header)}",
            f"-I{_quote(lp64(platform_dir))}", f"-I{_quote(port_include)}",
            f"-I{_quote(lp64(TOML_DIR))}", f"-I{_quote(lp64(KCP_DIR))}",
            # (the menus' XML parser's own headers, not rewritten: Expat is
            # built with the host's ABI, below)
            f"-I{EXPAT_DIR}",
            # (Link Profile's QR encoder's, likewise)
            f"-I{QRCODEGEN_DIR}",
            # (public games' signatures', likewise)
            f"-I{MONOCYPHER_DIR}",
            # (the port's zlib's, likewise: its API is its own types)
            f"-I{ZLIB_DIR}",
            # (and Zstandard's, likewise)
            f"-I{ZSTD_DIR / 'lib'}",
            # (and Opus's: voice.c's codec)
            f"-I{OPUS_DIR / 'include'}",
            f"-I{_quote(lp64(Path('source')))} -I{_quote(lp64(Path('source/cseries')))}",
            host.host_include, f"-idirafter {xdk}",
        ])
        posix_cflags = " ".join([*host.target_flags, *host.posix_flags, f"-I{platform_dir}", host.host_include,
                                 *game_browser_defines(sln)])
        mbedtls_include = f"-I{MBEDTLS_DIR / 'include'}"
        # (the platform layer: the manifest's platform set, each unit as its
        # tags say; host-abi, the host's own ABI, as posix_*.c)
        for source in modules.units("platform"):
            if str(source) in excluded:
                continue
            if modules.has(source, "tls"):
                add(source, f"{posix_cflags} {mbedtls_include}", native=True)
            elif modules.has(source, "upnp"):
                add(source, f"{posix_cflags} -I{MINIUPNPC_DIR / 'include'} -DMINIUPNP_STATICLIB", native=True)
            elif modules.has(source, "stb"):
                add(source, f"{posix_cflags} -I{STB_DIR}", native=True)
            elif modules.has(source, "vulkan-headers"):
                add(source, f"{posix_cflags} -I{VULKAN_HEADERS_DIR}", native=True)
            elif modules.has(source, "host-abi"):
                add(source, posix_cflags, native=True)
            elif modules.has(source, "version"):
                add(lp64(source), f"{platform_cflags} {updater_defines(getattr(sln, 'port_release', False))}")
            elif modules.has(source, "movies") or modules.has(source, "vaapi"):
                add(lp64(source), " ".join([platform_cflags, *host.ffmpeg_cflags]))
            elif modules.has(source, "stb-beside"):
                # (they include stb by a path from their own folder: the
                # copy's folder has no third_party beside it, the original's has)
                add(lp64(source), f"{platform_cflags} -idirafter {LINUX_PORT_DIR / 'src'}")
            else:
                add(lp64(source), platform_cflags)
        # (the dedicated server's own platform units, with the version's
        # defines as updater.c: tools/server_build.py)
        for source in host.platform_sources:
            add(lp64(source), f"{platform_cflags} {updater_defines(getattr(sln, 'port_release', False))}")
        # the high-res HUD's textures (port/assets/hud; port/linux/src/hud_hires.c),
        # with the platform units' flags: its table is hud_hires.h's, from the
        # 64-bit tree
        for source in generated_sources:
            add(source, platform_cflags)
        # the host's own platform units, with its ABI
        for source in host.host_sources:
            if source.as_posix() not in excluded:
                add(source, posix_cflags, native=True)
        native_third_party = [*host.target_flags, "-std=gnu11", OPTIMISATION, "-g", "-w", *host.third_party_flags]
        for source in sorted((MBEDTLS_DIR / "library").glob("*.c")):
            add(source, " ".join([*native_third_party, mbedtls_include, f"-I{MBEDTLS_DIR / 'library'}"]),
                native=True)
        # the Steam content client (port/linux/src/steam_content; steam_bridge_pipe.c),
        # with the host's ABI: plain types across its interface; Mbed TLS,
        # zlib, Zstandard and the LZMA SDK's decoder (port/third_party/lzma)
        if host.compressed_maps:
            steam_content_flags = " ".join([posix_cflags, mbedtls_include, f"-I{ZLIB_DIR}", f"-I{ZSTD_DIR / 'lib'}",
                                            f"-I{LZMA_DIR}", *ZLIB_DEFINES])
            for source in modules.units("steam-content"):
                add(source, steam_content_flags, native=True)
            add(LZMA_DIR / "LzmaDec.c", " ".join(native_third_party), native=True)
        for source in miniupnpc_sources():
            add(source, " ".join([*native_third_party, *MINIUPNPC_DEFINES,
                                  f"-I{MINIUPNPC_DIR / 'include'}", f"-I{MINIUPNPC_DIR / 'src'}"]),
                native=True)
        # the menus' XML parser (port/third_party/expat; menu_files.c), with the
        # host's ABI: it holds nothing of the Xbox's, and its API is its own
        # types (expat.h, which menu_files.c includes unrewritten)
        for name in EXPAT_SOURCES:
            add(EXPAT_DIR / name, " ".join([*native_third_party, f"-I{EXPAT_DIR}"]), native=True)
        # Link Profile's QR encoder (port/third_party/qrcodegen; browser.c),
        # with the host's ABI too: its long is the host's (LONG_MAX)
        add(QRCODEGEN_DIR / "qrcodegen.c", " ".join(native_third_party), native=True)
        # public games' signatures (port/third_party/monocypher; p2p_crypto.c),
        # with the host's ABI: its API is bytes and size_t
        for name in ("monocypher.c", "monocypher-ed25519.c"):
            add(MONOCYPHER_DIR / name, " ".join(native_third_party), native=True)
        # the port's zlib (port/third_party/zlib; hud_hires.c, updater.c,
        # xgpu_post.c), with the host's ABI: its API is its own types (uLong)
        for name in ZLIB_SOURCES:
            add(ZLIB_DIR / name, " ".join([*native_third_party, *ZLIB_DEFINES]), native=True)
        # Zstandard's decoder (port/third_party/zstd; map_compressed.c), with
        # the host's ABI too: its API is size_t and its own types
        if host.compressed_maps:
            for name in ZSTD_SOURCES:
                add(ZSTD_DIR / name, " ".join([*native_third_party, *ZSTD_DEFINES]), native=True)
        # voice chat's codec (port/third_party/opus; voice.c), with the
        # host's ABI: its API is ints, floats and its own types; a build
        # without voice.c (the dedicated server) leaves it out
        if VOICE_SOURCE not in excluded:
            for source in opus_sources():
                add(source, " ".join([*native_third_party, "-std=gnu11", *OPUS_DEFINES,
                                      *(f"-I{OPUS_DIR / name}" for name in ("include", "celt", "silk", "silk/float"))]),
                    native=True)
        # mods' Lua scripts' Lua (port/third_party/lua; lua_scripting.c), with
        # the host's ABI: its API is its own types
        if host.lua:
            for source in lua_sources():
                add(source, " ".join([*native_third_party, f"-I{LUA_DIR}"]), native=True)
        # the ragdolls' physics, Rukus, and its C face (port/third_party/rukus;
        # ragdolls.c), with the host's ABI: the C face takes only ints,
        # floats and pointers (physics_jolt.h)
        if host.jolt:
            for source in jolt_sources(host.halo2):
                add(source, jolt_cflags(host.target_flags, host.halo2), native=True)
        third_party = " ".join([abi, "-std=gnu11", "-w"])
        add(lp64(TOML_DIR / "tomlc17.c"), third_party)
        add(lp64(KCP_DIR / "ikcp.c"), third_party)
        for source in musl_math_sources():
            add(source, " ".join([abi, "-std=gnu11", "-w", f"-I{MUSL_MATH_DIR}/include",
                                  f"-include {MUSL_MATH_DIR}/include/libm.h"]))
        return units

    def objects(self, host: Lp64Host, generated_sources: List[Path], obj_dir: Path,
                extra_cflags: List[str] = [], implicit_inputs: Sequence[Path] = ()) -> List[Path]:
        """the objects of every unit, compiled into obj_dir; extra_cflags go
        to the units with the Xbox's ABI (link-time optimisation), and every
        unit waits for implicit_inputs (a portable build's system root)"""
        objects = []
        extra = " ".join(extra_cflags)
        for unit in self.units(host, generated_sources):
            # (a rewritten copy's object sits where the original's would)
            relative = unit.source.relative_to(self.lp64_dir) if self.lp64_dir in unit.source.parents else unit.source
            obj = obj_dir / relative.with_suffix(".o")
            objects.append(obj)
            self.n.build(outputs=obj, rule=f"{self.name}_cc", inputs=unit.source,
                         implicit=[self.semantics_header, self.platform_semantics_header, *implicit_inputs],
                         order_only=[self.build_dir / "lp64.stamp"],
                         variables={"cflags": unit.cflags if unit.native or not extra
                                    else f"{unit.cflags} {extra}"})
        return objects
