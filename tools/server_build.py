"""Ninja rules for ChupathingyCE's dedicated server (``ninja server``,
``ninja server-x86``, ``ninja server-x64``, ``ninja server-arm64``).

The server (server/README.md) is the game itself, the same sources and
network code as the Linux builds (tools/linux_build.py for x86,
tools/lp64_build.py for x64 and arm64), with the dedicated server's director
(port/linux/host) and without anything a player sits in front of: SDL's window,
input and sound are replaced by port/linux/host's headless units, so the
program links only the C library (and, with Halo 2 mode, the C++ library for
Jolt Physics, below). It needs SDL's headers to compile (the
renderer's OpenGL declarations, which it never calls), fetched once from
SDL's release (SDL_TARBALL_URL), never its library.

Linked against musl (Alpine Linux, as tools/ci_build.py --alpine builds it, or
any musl host), the server is one static executable that runs on any Linux
of its architecture: no libraries, no loader, no glibc version to match.
Against glibc (a developer's machine) it is an ordinary dynamically linked
program that needs only the C library (and the C++ library with Halo 2 mode).

A server with Halo 2 mode (configure.py --halo2) moves Halo 2's loose props
on Jolt Physics (Rukus, port/third_party/rukus; HALO_JOLT), as the players'
games and their listen hosts do, so the machine that runs the game and the
players it sends the props to step them alike (ragdolls_props.c picks the
engine the same way everywhere: HALO_PHYSICS_ENGINE). Jolt's C++ needs the
C++ library: with musl, its static archive (libstdc++.a, Alpine's
libstdc++-dev) and libgcc's, linked into the one executable. A server
without Halo 2 mode builds no Jolt: Halo 1 has nothing on it on a server
(the ragdolls are drawn only: halo_port_features.h).

Targets, where this machine can link them:
  server-x86    32-bit x86 (i686 and up, SSE2): an x86 host, or an x86-64
                glibc host with 32-bit glibc (as ``ninja linux``)
  server-x64    x86-64: an x86-64 host
  server-arm64  64-bit ARM (ARMv8-A): an arm64 host
  server        every one of them this machine can link
Each writes build/server-<arch>/chupathingyce-server.
"""

import glob
import json
import os
import platform
import sys
from dataclasses import dataclass
from pathlib import Path
from types import SimpleNamespace
from typing import Any, Dict, List, Optional

from .embed_assets import hud_assets_build, hud_configure_inputs, ui_fonts_build
from .embed_webui import webui_inputs
from .linux64_build import LINUX64_GAME_FLAGS, LINUX64_POSIX_FLAGS
from .linux_build import (
    MBEDTLS_DIR,
    MONOCYPHER_DIR,
    PORT_CONFIG,
    QRCODEGEN_DIR,
    Linux32Units,
    _load_port_config,
    compile_launcher,
    linux32_objects,
    lto_flags,
    march_flag,
)
from .host_sources import HOST_DIR, HOST_UNITS_DIR
from .modules import manifest
from .lp64_build import Lp64Build, Lp64Host, lp64_configure_inputs, lp64_excluded
from .ninja_syntax import Writer
# (SDL's headers: tools/sdl_headers.py; these names stay importable from here,
# as the console ports' builds import them)
from .sdl_headers import (SDL_HEADERS_DIR, SDL_INCLUDE, SDL_TARBALL_SHA256, SDL_TARBALL_URL,  # noqa: F401
                          SDL_VERSION, THIRD_PARTY, fetch_sdl_headers)

SERVER_DIR = Path("server")
SERVER_PLATFORM_DIR = SERVER_DIR / "platform"


def _unit(name: str) -> Path:
    """a server unit by its name, wherever the module manifest has it
    (tools/modules.txt: the server-host and server-platform sets)"""
    return manifest().find(name)


# the server's own platform units, with the Xbox's ABI (they stand in for
# the ones it leaves out)
SERVER_PLATFORM_SOURCES = [_unit("server_platform.c"), _unit("server_input.c")]
# and with the host's ABI: SDL's few utility functions, glibc's backtrace,
# and the console (and its line editing), control API and web admin page, and their HTTPS (server/docs/admin.md;
# the page's files are embedded by tools/embed_webui.py), and the GameSpy-style
# status queries and heartbeats (gamespy_listing.c) and Custom Edition's join
# wire on the same port (ce_transport.c, ce_messages.c)
SERVER_NATIVE_SOURCES = [_unit("sdl_headless.c"), _unit("backtrace.c"),
                         _unit("control_protocol.c"), _unit("control_web.c"),
                         _unit("control_tls.c"), _unit("server_control.c"),
                         _unit("server_terminal.c"),
                         _unit("control_roles.c"), _unit("control_accounts.c"),
                         _unit("server_roles.c"), _unit("control_link_protocol.c"),
                         _unit("control_link.c"), _unit("server_events.c"),
                         _unit("gamespy_listing.c"), _unit("ce_transport.c"),
                         _unit("ce_messages.c"), _unit("server_bans.c"), _unit("server_ban_file.c"),
                         _unit("delta_only.c"), _unit("report_queue.c"), _unit("combat_log_file.c"),
                         _unit("server_joins.c")]
# the Windows server's own (tools/windows_build.py, ninja server-windows64):
# Ctrl+C, and the Windows service
SERVER_WINDOWS_SOURCES = [_unit("server_windows.c")]
SERVER_WEBUI_DIR = SERVER_DIR / "webui"
# the window, input and self-updater the server has none of, and voice (a
# server relays it, never decoding it, and links no Opus): the manifest's
# not-server tag
SERVER_EXCLUDED = {path.as_posix() for path in manifest().tagged("not-server")}
SERVER_DEFINES = ["-DHALO_SERVER"]
OUTPUT_NAME = "chupathingyce-server"

# a static program's threads get the stack glibc's do (musl's default is
# 128 KB; it takes its default from the executable's PT_GNU_STACK)
STATIC_LDFLAGS = ["-static", "-Wl,-z,stack-size=8388608"]


@dataclass
class ServerModule:
    """a dedicated server's module (configure.py --server-module DIR): a
    repository of its own whose units the server compiles as port/linux/game's,
    with the defines its server_module.json names ({"defines": ["NAME=1"]}),
    every unit of the server's build seeing them (the game's hooks for it are
    behind them: a server without the module is as it is)"""
    root: Path
    sources: List[Path]
    folders: List[Path]
    defines: List[str]


def server_modules(sln: Any) -> List[ServerModule]:
    """the server's modules (configure.py --server-module), their paths
    relative to the game's root"""
    found = []
    for directory in getattr(sln, "server_modules", None) or []:
        root = Path(os.path.relpath(Path(directory).resolve()))
        description = root / "server_module.json"
        if not description.is_file():
            sys.exit(f"configure.py: --server-module {directory}: no server_module.json there")
        with open(description, "r", encoding="utf-8") as f:
            config = json.load(f)
        sources = sorted(path for path in root.rglob("*.c") if "tests" not in path.relative_to(root).parts)
        folders = sorted({path.parent for path in root.rglob("*.h")} | {path.parent for path in sources})
        found.append(ServerModule(root, sources, folders, [f"-D{define}" for define in config.get("defines", [])]))
    return found


def server_module_inputs(sln: Any) -> List[Path]:
    """what re-runs configure.py for the modules: their descriptions and folders"""
    return [path for module in server_modules(sln) for path in (module.root / "server_module.json", *module.folders)]


@dataclass
class ServerArch:
    # x86, x64, arm64: the target's and the download's name
    name: str
    # the native 64-bit build's machinery (tools/lp64_build.py), or the
    # 32-bit one's (tools/linux_build.py)
    lp64: bool
    # platform.machine()'s names for it
    machines: List[str]
    # the target with glibc (as the other Linux builds give it); with musl,
    # the compiler's own (an Alpine host's), and only on its architecture
    gnu_target: List[str]
    musl_target: List[str]
    # every unit's further flags
    flags: List[str]


SERVER_ARCHES: Dict[str, ServerArch] = {
    "x86": ServerArch("x86", False, ["i386", "i486", "i586", "i686", "x86"],
                      ["--target=i686-linux-gnu", "-m32"], ["-m32"], []),
    "x64": ServerArch("x64", True, ["x86_64", "amd64"], ["--target=x86_64-linux-gnu"], [], []),
    # (char is unsigned on ARM Linux; the game, as MSVC, has it signed, as
    # every other build does)
    "arm64": ServerArch("arm64", True, ["aarch64", "arm64"], ["--target=aarch64-linux-gnu"], [], ["-fsigned-char"]),
}


def host_arch() -> Optional[str]:
    """this machine's architecture, by the server's names (None: none): its
    C library's, which for musl is its loader's name (a 32-bit system on a
    64-bit kernel, an i386 container, says x86_64 in uname)"""
    loaders = glob.glob("/lib/ld-musl-*.so.1")
    machine = (loaders[0][len("/lib/ld-musl-"):-len(".so.1")] if loaders else platform.machine()).lower()
    for arch in SERVER_ARCHES.values():
        if machine in arch.machines:
            return arch.name
    return None


def host_libc() -> str:
    """musl or glibc"""
    return "musl" if glob.glob("/lib/ld-musl-*.so.1") else "glibc"


def buildable_arches() -> List[str]:
    """the servers this machine can link (Linux only)"""
    if not sys.platform.startswith("linux"):
        return []
    arch = host_arch()
    if arch is None:
        return []
    if host_libc() == "glibc" and arch == "x64":
        # (the 32-bit one with the 32-bit glibc ``ninja linux`` uses)
        return ["x86", "x64"]
    return [arch]


def server_march(arch: ServerArch, sln: Any) -> str:
    """the instruction set: the x86 builds' (march_flag), or for arm64 the
    first 64-bit ARM (a Raspberry Pi 3 or 4) with --portable, this machine's
    otherwise"""
    if arch.name == "arm64":
        return "-march=armv8-a" if getattr(sln, "port_portable", False) else "-mcpu=native"
    return march_flag(sln)


def server_configure_inputs() -> List[Path]:
    """Files whose change must re-run configure.py."""
    if not PORT_CONFIG.is_file():
        return [Path(__file__)]
    return [Path(__file__), Path("tools/sdl_headers.py"), HOST_DIR, HOST_UNITS_DIR, SERVER_PLATFORM_DIR, SERVER_WEBUI_DIR, Path("tools/embed_webui.py"),
            *lp64_configure_inputs(), *hud_configure_inputs()]


def webui_build(n: Writer, prefix: str, output: Path) -> List[Path]:
    """Emits the rule that embeds the web admin page's files
    (tools/embed_webui.py); returns [output]."""
    n.rule(
        name=f"{prefix}_embed_webui",
        command="$python tools/embed_webui.py $out",
        description=f"{prefix.upper()} EMBED $out",
    )
    n.build(outputs=output, rule=f"{prefix}_embed_webui", implicit=[Path("tools/embed_webui.py"), *webui_inputs()])
    return [output]


def _link_rule(n: Writer, name: str, static: bool) -> None:
    check = "tools/linux_link_check.py" + (" --static" if static else "")
    n.rule(
        name=f"{name}_link",
        command=f"${name}_cc $ldflags -o $out @$out.rsp $libs && $python {check} $out.rsp $out",
        description=f"{name.upper()} LINK $out",
        rspfile="$out.rsp",
        rspfile_content="$in_newline",
    )


def _link_flags(static: bool, target: List[str], lto_ldflags: List[str]) -> str:
    # (not position-independent, as the other Linux builds: a crash report's
    # addresses are the executable's own; a static one is not anyway)
    return " ".join([*target, "-g", *(STATIC_LDFLAGS if static else ["-no-pie"]), *lto_ldflags])


def generate_server_build(n: Writer, sln: Any) -> None:
    if not PORT_CONFIG.is_file():
        # a checkout without the port (or a test fixture): nothing to emit
        return
    arches = buildable_arches()
    if not arches or not fetch_sdl_headers():
        return
    config = _load_port_config()
    libc = host_libc()
    static = libc == "musl"
    # (the game's 16-bit wchar_t over musl's: port/linux/include/halo_linux_prefix.h)
    defines = [*SERVER_DEFINES, *(["-DHALO_MUSL"] if static else [])]
    # (a server module's defines, every unit's: configure.py --server-module)
    modules = server_modules(sln)
    defines += [define for module in modules for define in module.defines]
    module_sources = [source for module in modules for source in module.sources]
    module_folders = [folder for module in modules for folder in module.folders]
    cc = sln.linux_cc or "clang"
    # the server always has the game list and the dedicated server's director
    server_sln = SimpleNamespace(**vars(sln))
    server_sln.game_browser = True
    # (Jolt Physics for Halo 2 mode's props, as the players' games: the
    # module docstring; configure.py --without-ragdolls leaves it out, as it
    # does from theirs)
    jolt = bool(getattr(server_sln, "halo2", False)) and getattr(sln, "with_ragdolls", True)
    # (SDL's headers; Monocypher's, for the control API's credentials; Mbed
    # TLS's, for its HTTPS beyond the machine: control_tls.c, whose library
    # the game list's requests already link)
    include_flags = [f"-I{SDL_INCLUDE}", f"-I{MONOCYPHER_DIR}", f"-I{MBEDTLS_DIR / 'include'}", f"-I{QRCODEGEN_DIR}"]

    n.comment(f"The dedicated server (ninja server; tools/server_build.py): {', '.join(arches)}, "
              f"{'static, musl' if static else 'glibc'}")
    outputs = []
    for name in arches:
        arch = SERVER_ARCHES[name]
        rule_name = f"server-{name}"
        build_dir: Path = sln.build_dir / f"server-{name}"
        output = build_dir / OUTPUT_NAME
        target = arch.musl_target if static else arch.gnu_target
        march = server_march(arch, sln)
        lto_cflags, lto_ldflags = lto_flags(sln, build_dir / "thinlto-cache")
        generated = (hud_assets_build(n, rule_name, build_dir / "generated" / "hud_hires_assets.c")
                     + ui_fonts_build(n, rule_name, build_dir / "generated" / "ui_fonts.c", server_sln,
                                    prompt_fonts="none"))
        # (the web admin page's files: plain bytes, with the host's ABI as
        # control_web.c, which serves them)
        native_sources = SERVER_NATIVE_SOURCES + webui_build(n, rule_name, build_dir / "generated" / "webui_assets.c")

        # (Halo 2 mode, and so Jolt, is the 64-bit servers' only)
        arch_jolt = jolt and arch.lp64
        # (Jolt's C++ library: with -static, libstdc++.a and libgcc's archives)
        libs = " ".join([*(["-lstdc++"] if arch_jolt else []), "-lm", "-lpthread"])
        if arch.lp64:
            lp64 = Lp64Build(n, server_sln, rule_name, cc, extra_roots=[SERVER_PLATFORM_DIR, *module_folders])
            host = Lp64Host(
                name=rule_name,
                compressed_maps=True,
                target_flags=[*target, march, *arch.flags, *defines],
                game_flags=LINUX64_GAME_FLAGS,
                posix_flags=LINUX64_POSIX_FLAGS,
                host_include=" ".join(include_flags),
                third_party_flags=["-fno-builtin-wcslen"],
                excluded=set(lp64_excluded()) | SERVER_EXCLUDED,
                host_sources=native_sources,
                platform_sources=SERVER_PLATFORM_SOURCES,
                # (SAPP's Lua scripts: port/linux/game/lua_sapp.c)
                lua=True,
                # (Halo 2 mode's props on Jolt Physics: the module docstring)
                jolt=arch_jolt,
                # (Halo 2 mode's units, 64-bit servers only: configure.py --halo2)
                halo2=getattr(sln, "halo2", False),
                game_unit_sources=module_sources,
                game_unit_flags=[f"-iquote {lp64.lp64(folder)}" for folder in module_folders],
            )
            objects = lp64.objects(host, generated, build_dir / "obj", lto_cflags)
        else:
            n.variable(f"{rule_name}_cc", cc)
            n.rule(
                name=f"{rule_name}_cc",
                command=f"{compile_launcher(sln)}${rule_name}_cc -MMD -MF $out.d $cflags -c $in -o $out",
                description=f"{rule_name.upper()} CC $out",
                depfile="$out.d",
                deps="gcc",
            )
            # (the 32-bit game's MSVC semantics headers, ``ninja linux``'s)
            linux_dir = sln.build_dir / "linux"
            units = Linux32Units(
                sln=server_sln, config=config, game_browser=True,
                semantics_header=linux_dir / "halo_msvc_semantics.h",
                platform_semantics_header=linux_dir / "platform_msvc_semantics.h",
                embedded_assets=generated, rule=f"{rule_name}_cc", target_flags=target,
                extra_flags=[*arch.flags, *defines, *(f"-iquote {folder}" for folder in module_folders)],
                excluded=SERVER_EXCLUDED, platform_sources=SERVER_PLATFORM_SOURCES, native_sources=native_sources,
                include_flags=include_flags, lua=True, game_unit_sources=module_sources,
            )
            objects = linux32_objects(n, units, build_dir / "obj", lto_cflags, [])
        _link_rule(n, rule_name, static)
        n.build(
            outputs=output,
            rule=f"{rule_name}_link",
            inputs=objects,
            variables={"ldflags": _link_flags(static, target, lto_ldflags), "libs": libs},
            implicit=[Path("tools/linux_link_check.py")],
        )
        n.build(outputs=f"server-{name}", rule="phony", inputs=output)
        outputs.append(output)
    n.build(outputs="server", rule="phony", inputs=outputs)
    n.newline()
