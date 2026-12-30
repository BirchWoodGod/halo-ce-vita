"""Ninja rules for the native 64-bit Android build (``ninja android64``).

The game and the platform layer shared with Linux (port/linux), compiled as
native AArch64 code (LP64) for Android with the NDK's clang and bionic, as
the other 64-bit builds compile them (tools/lp64_build.py: HALO_64BIT and
the `long` rewrite), and linked into libmain.so, the library SDL3's
SDLActivity loads and whose SDL_main it calls. SDL3 and OpenGL ES 3 are
called directly, and the game's memory is not tied to the low 4 GB of the
process, where ART's heap lives (port/android/README.md).

HALO_ANDROID selects what the Android port does differently from the
desktop (OpenGL ES, touch controls, the app's storage); HALO_64BIT, the
64-bit code paths. port/android/native64 holds the entry point, logging and
the storage paths (android64_main.c); port/android/host has OpenGL ES's
helpers (host_gl.c), the touch controls' state (host_touch.c) and the Vulkan
renderer's backend (host_vk*.c).

The Xbox address space is wherever the process has 4 GB free
(source/cseries/xbox_address.h, port/linux/src/xbox_memory.c), not at a
fixed address: on some devices ART's heaps hold 0x80000000.

The result, build/android64/jniLibs/arm64-v8a (libmain.so and SDL3's
libSDL3.so) and build/android64/assets, is packaged by the app's Gradle
module (``ninja android64_apk``;
port/android/app/build.gradle). The two libraries are linked into
build/android64/symbols/arm64-v8a with their debug information, which a
crash report's addresses are read with (tools/ci_build.py keeps them), and
the app gets them stripped: libmain.so is about 160 MB with it and 52 MB
without, and the phone holds it unpacked.
"""

from pathlib import Path
from typing import Any, List

from .android_build import (
    ANDROID_API,
    ANDROID_SDL,
    GLSLANG_DIR,
    GLSLANG_TAG,
    SDL_DIR,
    _find_ndk,
    fetch_third_party,
    fetch_vulkan_third_party,
    ndk_toolchain,
    sdl3_rules,
    vulkan_rules,
)
from .bgfx_build import BgfxTarget, bgfx_available, bgfx_build, bgfx_include_flags
from .embed_assets import hud_assets_build, hud_configure_inputs, ui_fonts_build
from .linux_build import MBEDTLS_DIR, OPTIMISATION, ffmpeg_build, lto_flags
from .lp64_build import (
    LINUX_PORT_CONFIG,
    Lp64Build,
    Lp64Host,
    _quote,
    lp64_configure_inputs,
    lp64_excluded,
    lp64_game_flags,
)
from .modules import manifest
from .ninja_syntax import Writer
from .third_party_notices import ninja_build as ninja_notices

PORT_DIR = Path("port/android")
NATIVE_DIR = PORT_DIR / "native64"
ANDROID64_TARGET = f"--target=aarch64-linux-android{ANDROID_API}"

# bionic has no strict-ISO mode the game's headers could rely on; what the
# game needs is declared, which -Werror=implicit-function-declaration checks
ANDROID64_GAME_FLAGS = lp64_game_flags([])

# Platform files named posix_*.c talk to bionic only, with the host's own
# ABI and no rewrite (their boundary types are posix.h's).
ANDROID64_POSIX_FLAGS = [
    "-std=gnu11",
    "-D_GNU_SOURCE",
    OPTIMISATION,
    "-g",
    "-Wall",
    "-Werror=incompatible-pointer-types",
    "-Werror=int-conversion",
]

# (zlib: the Vulkan driver loader reads adrenotools archives, host_vk_driver.c)
LIBRARIES = ["SDL3", "GLESv3", "EGL", "log", "android", "m", "dl", "z"]


def android64_configure_inputs() -> List[Path]:
    """Files whose change must re-run configure.py."""
    if not LINUX_PORT_CONFIG.is_file():
        return [Path(__file__)]
    return [Path(__file__), NATIVE_DIR, PORT_DIR / "host", PORT_DIR / "vulkan", *lp64_configure_inputs(),
            *hud_configure_inputs()]


def generate_android64_build(n: Writer, sln: Any) -> None:
    if not LINUX_PORT_CONFIG.is_file() or not NATIVE_DIR.is_dir():
        return
    ndk = Path(sln.android_ndk) if getattr(sln, "android_ndk", None) else _find_ndk()
    if not ndk or not ndk.is_dir():
        n.comment("Native 64-bit Android build: no NDK found (set ANDROID_NDK_HOME or pass --android-ndk)")
        return
    toolchain = ndk_toolchain(ndk)
    if not toolchain:
        n.comment("Native 64-bit Android build: the NDK has no LLVM toolchain")
        return
    validation = bool(getattr(sln, "android_vulkan_validation", False))
    try:
        # (SDL3, built by sdl3_rules below; the Vulkan renderer's glslang
        # and libadrenotools)
        fetch_third_party()
        fetch_vulkan_third_party(validation)
    except Exception as error:  # noqa: BLE001 - reported, the build left out
        n.comment(f"Native 64-bit Android build: cannot fetch SDL3/glslang/libadrenotools ({error})")
        return
    build_dir: Path = sln.build_dir / "android64"
    jni_dir = build_dir / "jniLibs" / "arm64-v8a"
    # (with their debug information, for crash reports; the app's are stripped)
    symbols_dir = build_dir / "symbols" / "arm64-v8a"
    linked_main = symbols_dir / "libmain.so"
    libmain = jni_dir / "libmain.so"
    staged_sdl = jni_dir / "libSDL3.so"
    cc = toolchain / "bin" / "clang"

    n.comment("Native 64-bit Android build (ninja android64); see port/android/README.md")
    sdl3_rules(n, ndk)
    lp64 = Lp64Build(n, sln, "android64", _quote(cc))
    target_flags = [
        ANDROID64_TARGET,
        # a shared library (SDLActivity loads it)
        "-fPIC",
        "-DHALO_ANDROID=1",
        # the Vulkan renderer, opt-in (display.renderer = "vulkan";
        # port/linux/src/d3d8_vk.inl, port/android/host/host_vk*.c)
        "-DHALO_VULKAN=1",
        # the folder of its SPIR-V cache is named for the compiler (host_vk_shaders.c)
        f"-DHOST_VK_GLSLANG_TAG='\"{GLSLANG_TAG}\"'",
        # (char is unsigned on ARM Linux and Android; the game, as MSVC, has
        # it signed, as every other build does: tools/server_build.py)
        "-fsigned-char",
    ]
    # the movies' FFmpeg, for this target (configure.py --without-ffmpeg: the
    # stubs, and the game skips the movies)
    ffmpeg_cflags: List[str] = []
    ffmpeg_libs: List[str] = []
    ffmpeg_inputs: List[Path] = []
    if getattr(sln, "with_ffmpeg", True):
        ffmpeg_cflags, ffmpeg_libs, ffmpeg_stamp, ffmpeg_archives = ffmpeg_build(
            n, "android64", build_dir / "ffmpeg", _quote(cc), "android", "aarch64", [ANDROID64_TARGET, "-fPIC"])
        ffmpeg_inputs = [ffmpeg_stamp, *ffmpeg_archives]
    # bgfx's Vulkan renderer, to test beside the Vulkan renderer above
    # (display.renderer = "bgfx"; tools/bgfx_build.py, game issue #1800)
    use_bgfx = bgfx_available(sln)
    bgfx_libraries = bgfx_build(n, BgfxTarget(
        name="android64", platform="android", cc=_quote(cc), target_flags=[ANDROID64_TARGET],
        build_dir=build_dir / "bgfx", archive_command=f"rm -f $out && {_quote(toolchain / 'bin' / 'llvm-ar')} crs $out $in",
    )) if use_bgfx else []
    # (the app's units: the manifest's android64 set and two of android-host's)
    modules = manifest()
    host = Lp64Host(
        name="android64",
        # Halo PC maps compressed with Chimera's chimera-compress (zstd), as
        # the desktop builds read them (port/common/content/host/map_compressed.c, #2080)
        compressed_maps=True,
        target_flags=target_flags,
        game_flags=ANDROID64_GAME_FLAGS,
        posix_flags=ANDROID64_POSIX_FLAGS,
        # (bgfx's headers ahead of the Vulkan renderer's glslang: d3d8_bgfx.inl
        # calls the glslang built into libmain.so)
        host_include=" ".join([*(bgfx_include_flags() if use_bgfx else []), f"-I{SDL_DIR / 'include'}",
                               f"-I{PORT_DIR / 'include'}", f"-I{PORT_DIR / 'host'}", f"-I{GLSLANG_DIR}",
                               f"-I{MBEDTLS_DIR / 'include'}"]),
        third_party_flags=["-fno-builtin-wcslen"],
        # mods' Lua scripts (linux_build.py, LUA_DEFINES), as on the desktop:
        # Chimera's scripts, global and a map's own, and SPV3's HUD, skulls
        # and abilities, in the same sandbox
        lua=True,
        # Rukus's Jolt Physics (port/third_party/rukus) with Halo 2 mode,
        # whose physics are built on it (the ragdolls come with it, as on
        # the desktop); without the mode the app is as it was
        jolt=getattr(sln, "halo2", False) and getattr(sln, "with_ragdolls", True),
        # (Halo 2 mode's units: configure.py --halo2)
        halo2=getattr(sln, "halo2", False),
        excluded=set(lp64_excluded()),
        # the app's entry point and services (port/android/native64), and the
        # OpenGL ES helpers and touch controls (port/android/host)
        host_sources=[*modules.units("android64"), modules.find("host_gl.c"),
                      modules.find("host_touch.c"),
                      # the Vulkan renderer's backend
                      *modules.units("android-host", tag="vulkan")],
        ffmpeg_cflags=ffmpeg_cflags,
    )
    generated_sources = (hud_assets_build(n, "android64", build_dir / "generated" / "hud_hires_assets.c")
                         + ui_fonts_build(n, "android64", build_dir / "generated" / "ui_fonts.c", sln,
                                        prompt_fonts="steam_controller"))
    lto_cflags, lto_ldflags = lto_flags(sln, build_dir / "thinlto-cache")
    objects = lp64.objects(host, generated_sources, build_dir / "obj", lto_cflags, ffmpeg_inputs)

    n.rule(
        name="android64_link",
        command=(
            "$android64_cc $ldflags -o $out @$out.rsp $libs"
            " && $python tools/linux_link_check.py $out.rsp"
        ),
        description="ANDROID64 LINK $out",
        rspfile="$out.rsp",
        rspfile_content="$in_newline",
    )
    n.build(
        outputs=linked_main,
        rule="android64_link",
        inputs=objects,
        implicit=[ANDROID_SDL, Path("tools/linux_link_check.py"), *ffmpeg_inputs, *bgfx_libraries],
        variables={
            "ldflags": " ".join([
                ANDROID64_TARGET, "-shared", "-g", "-fuse-ld=lld", *lto_ldflags,
                # the library's own definitions first, as an executable's are
                # (the game's names that bionic or SDL3 also define)
                "-Wl,-Bsymbolic",
                # a build ID, which a crash report names its symbols by
                # (posix_crash.c; the NDK's linker writes none unasked)
                "-Wl,--build-id=sha1",
                # 16 KB pages (Android 15 and later)
                "-Wl,-z,max-page-size=16384",
                "-Wl,--no-undefined",
                # (the C++ runtime only for bgfx and Jolt, linked in: the
                # game is C)
            ]),
            "libs": " ".join([*(str(library) for library in bgfx_libraries), *ffmpeg_libs, f"-L{ANDROID_SDL.parent}",
                              *(f"-l{lib}" for lib in LIBRARIES),
                              *(["-lc++_static", "-lc++abi"] if bgfx_libraries or getattr(sln, "halo2", False) else [])]),
        },
    )
    n.rule(name="android64_copy", command="cp $in $out", description="ANDROID64 STAGE $out")
    # the app's copies, without the debug information and the symbols the
    # loader doesn't read (the build ID stays, which a crash report finds its
    # symbols by: tools/ci_build.py's build-ids.txt)
    n.rule(name="android64_strip",
           command=f"{_quote(toolchain / 'bin' / 'llvm-strip')} --strip-unneeded -o $out $in",
           description="ANDROID64 STRIP $out")
    n.build(outputs=libmain, rule="android64_strip", inputs=linked_main)
    n.build(outputs=symbols_dir / "libSDL3.so", rule="android64_copy", inputs=ANDROID_SDL)
    n.build(outputs=staged_sdl, rule="android64_strip", inputs=ANDROID_SDL)
    # internet play's MQTT brokers, in the APK: the app writes them beside
    # config.toml (android64_main.c)
    staged_brokers = build_dir / "assets" / "brokers.txt"
    n.build(outputs=staged_brokers, rule="android64_copy", inputs=Path("port/assets/network/brokers.txt"))
    # the library of known Xbox map packs, for the app's import: a pack's
    # maps go in its own folder, never over the disc's (MapImporter.java)
    staged_packs = build_dir / "assets" / "xbox_mod_maps.json"
    n.build(outputs=staged_packs, rule="android64_copy", inputs=Path("port/assets/maps/xbox_mod_maps.json"))
    # the game's license and the notices of everything else built in
    # (tools/third_party_notices.py), in the APK as in every download
    staged_licenses = ninja_notices(n, "android64", build_dir / "assets",
                                   ["sdl3", *(["ffmpeg"] if getattr(sln, "with_ffmpeg", True) else []), "vulkan-android",
                                    *(["bgfx"] if use_bgfx else [])])
    # the Vulkan renderer's shader compiler and driver loader, beside libmain.so
    staged_vulkan = vulkan_rules(n, "android64", ndk, build_dir, jni_dir, validation)
    n.build(outputs="android64", rule="phony",
            inputs=[libmain, staged_sdl, symbols_dir / "libSDL3.so", staged_brokers, staged_packs, *staged_licenses, *staged_vulkan])

    # the app (port/android/app, into its build-native64)
    apk = PORT_DIR / "app" / "build-native64" / "outputs" / "apk" / "debug" / "app-debug.apk"
    n.rule(
        name="android64_gradle",
        command=(f"cd {PORT_DIR} && ./gradlew --console=plain -q assembleDebug && "
                 "touch app/build-native64/outputs/apk/debug/app-debug.apk"),
        description="ANDROID64 GRADLE $out",
        pool="console",
    )
    n.build(outputs=apk, rule="android64_gradle",
            inputs=[libmain, staged_sdl, staged_brokers, staged_packs, *staged_licenses, *staged_vulkan])
    n.build(outputs="android64_apk", rule="phony", inputs=apk)
    n.newline()
