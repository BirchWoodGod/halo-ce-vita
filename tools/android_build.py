"""Ninja rules for the Android build (``ninja android``).

The Android port (port/android/README.md) runs the game as ILP32 AArch64
code - 32-bit pointers, as the game's data formats require - inside an
ordinary 64-bit Android app. This graph builds

- the guest image, build/android/halo_guest.elf: the game sources, the
  platform layer shared with the Linux port (port/linux/src) and the guest
  runtime (port/android/guest) with a subset of musl as its C library, all
  compiled by clang for arm64_32-apple-watchos, converted to ELF assembly
  (tools/android_asm_convert.py), assembled for AArch64 and linked at a fixed
  address below 4 GB;
- the host library, build/android/jniLibs/arm64-v8a/libmain.so, with the
  Android NDK: the loader and the services the guest calls, over SDL3;
- SDL3 itself, with the NDK's CMake toolchain file;

and stages both, with the SDL3 Java sources, for the Gradle project in
port/android/app, which ``ninja android_apk`` then assembles.
"""

import hashlib
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path
from typing import Any, Dict, List, Optional

from .linux_build import (CUSTOM_EDITION_DEFINES, MODS_DEFINES, LINUX_PROFILE, MBEDTLS_DIR, MINIUPNPC_DEFINES, MINIUPNPC_DIR, MUSL_MATH_DIR, STB_DIR,
                          XDK_INCLUDE, compile_launcher, game_browser_defines, game_defines_and_includes, game_sources, miniupnpc_sources,
                          musl_math_sources, pgo_mode, pgo_profile,
                          profile_use_flags, updater_defines, xdk_headers)
from .embed_assets import hud_assets_build, hud_configure_inputs, ui_fonts_build
from .host_sources import director_sources
from .modules import configure_inputs as modules_configure_inputs, manifest
from .ninja_syntax import Writer
from .third_party_notices import ninja_build as ninja_notices

PORT_DIR = Path("port/android")
LINUX_DIR = Path("port/linux")
BUILD = Path("build/android")
THIRD_PARTY = BUILD / "third_party"
# the TOML parser config.toml is read with (port/linux/src/port_config.c)
TOML_DIR = Path("port/third_party/tomlc17")
EXPAT_DIR = Path("port/third_party/expat")
EXPAT_SOURCES = ("xmlparse.c", "xmlrole.c", "xmltok.c")
KCP_DIR = Path("port/third_party/kcp")
QRCODEGEN_DIR = Path("port/third_party/qrcodegen")
MONOCYPHER_DIR = Path("port/third_party/monocypher")
# the port's zlib (port/third_party/zlib/zlib_prefixed.h): what inflates the
# maps, the menus' and the HUD's PNGs and the updates, data from anywhere,
# instead of the game's own 1.1.3 (its inflate only, its names prefixed z_)
ZLIB_DIR = Path("port/third_party/zlib")
ZLIB_SOURCES = ("adler32.c", "crc32.c", "inffast.c", "inflate.c", "inftrees.c", "uncompr.c", "zutil.c")
# (its names prefixed, and the one Z_PREFIX leaves, its error messages, which
# the game's zlib names the same)
ZLIB_DEFINES = ("-DZ_PREFIX", "-Dz_errmsg=z_port_errmsg")
MUSL_VERSION = "1.2.5"
MUSL_DIR = THIRD_PARTY / f"musl-{MUSL_VERSION}"
MUSL_URL = f"https://musl.libc.org/releases/musl-{MUSL_VERSION}.tar.gz"
# (the same file where musl's own site can't be reached: each is held to
# MUSL_SHA256 all the same)
MUSL_MIRRORS = (
    f"https://deb.debian.org/debian/pool/main/m/musl/musl_{MUSL_VERSION}.orig.tar.gz",
    f"https://sources.buildroot.net/musl/musl-{MUSL_VERSION}.tar.gz",
)
# (the download's SHA-256, and the tag's commit, when they were pinned)
MUSL_SHA256 = "a9a118bbe84d8764da0ea0d28b3ab3fae8477fc7e4085d90102b8596fc7c75e4"
SDL_TAG = "release-3.4.16"
SDL_COMMIT = "fa2c02bb6e21974a89ea9824bc53c9932abe5f9c"
SDL_DIR = THIRD_PARTY / "SDL3"
SDL_URL = "https://github.com/libsdl-org/SDL.git"
# SDL's Java side passes on a captured (relative) mouse's moves and buttons
SDL_ANDROID_MOUSE_PATCH = PORT_DIR / "patches" / "sdl-relative-mouse.patch"
ANDROID_API = 28
# the Vulkan renderer's shader compiler (port/android/VULKAN.md): loaded with dlopen, never linked
GLSLANG_TAG = "16.6.0"
# (the tag's commit: a tag can be moved, so the clone is checked against it)
GLSLANG_COMMIT = "e1b562a8bed273a02f30b59b66a5d499793cede5"
GLSLANG_DIR = THIRD_PARTY / "glslang"
GLSLANG_URL = "https://github.com/KhronosGroup/glslang.git"
# the Android release of the validation layer, only with --android-vulkan-validation
VALIDATION_VERSION = "1.4.363.0"
VALIDATION_URL = ("https://github.com/KhronosGroup/Vulkan-ValidationLayers/releases/download/"
                  f"vulkan-sdk-{VALIDATION_VERSION}/android-binaries-{VALIDATION_VERSION}.tar.gz")
VALIDATION_DIR = THIRD_PARTY / f"vulkan-validation-{VALIDATION_VERSION}"
VULKAN_DIR = PORT_DIR / "vulkan"
# loads a Vulkan driver of the app's own (host_vk_driver.c): Eden's fork of libadrenotools
# (BSD-2-Clause) at a pinned commit, with its submodule lib/linkernsbypass (the commit the
# superproject records) and port/android/vulkan/adrenotools.patch applied
ADRENOTOOLS_COMMIT = "8ba23b42d742545b709064d6e2523cdb86de68f5"
ADRENOTOOLS_DIR = THIRD_PARTY / "libadrenotools"
ADRENOTOOLS_URL = "https://github.com/eden-emulator/libadrenotools"
# the library and the hooks it loads by name from the native library directory
ADRENOTOOLS_HOOKS = ("libhook_impl.so", "libmain_hook.so", "libfile_redirect_hook.so", "libgsl_alloc_hook.so")

# The guest ABI: AArch64 code with 32-bit pointers (clang's only such target
# is Apple's arm64_32, whose Mach-O output is converted afterwards). The
# Darwin environment is hidden from the sources; the C library is musl.
GUEST_ABI_FLAGS = [
    "--target=arm64_32-apple-watchos",
    "-U__APPLE__",
    "-U__MACH__",
    "-fno-define-target-os-macros",
    "-D__linux__=1",
    "-D__unix__=1",
    "-DHALO_ANDROID=1",
    # ARMv8.0: nothing the emulator's binary translation or an older
    # device could lack (Darwin targets otherwise assume pointer
    # authentication and FP16)
    "-mcpu=cortex-a53",
    "-nostdinc",
    "-fshort-wchar",
    "-fno-stack-protector",
    "-fno-unwind-tables",
    "-fno-asynchronous-unwind-tables",
    "-femulated-tls",
    "-mllvm",
    "-aarch64-neon-syntax=generic",
    # no fused multiply-add: the game was written for x87/SSE arithmetic,
    # and its debug assertions (colours within 0..1, unit vectors) trip on
    # the different rounding of fused operations
    "-ffp-contract=off",
    "-O2",
]

# as the Linux build (tools/linux_build.py), minus what only x86 needs
GUEST_CODE_FLAGS = [
    "-fms-extensions",
    "-fcommon",
    "-fno-strict-aliasing",
    "-fwrapv",
    "-fno-delete-null-pointer-checks",
    "-fno-omit-frame-pointer",
    *(f"-fno-builtin-{name}" for name in (
        "wcslen", "wcsnlen", "wcschr", "wcsrchr", "wcscmp", "wcsncmp", "wcscpy",
        "wcsncpy", "wcscat", "wcsncat", "wmemchr", "wmemcmp", "wmemcpy",
        "wmemmove", "wmemset",
    )),
]

MUSL_DIRECTORIES = [
    "conf", "ctype", "dirent", "env", "errno", "exit", "fcntl", "internal",
    "locale", "malloc", "malloc/mallocng", "math", "mman", "multibyte",
    "prng", "sched", "select", "signal", "stat", "stdio", "stdlib", "string",
    "time", "unistd",
]
MUSL_FILES = [
    "thread/__lock.c", "thread/__wait.c", "thread/__timedwait.c",
    "thread/__syscall_cp.c", "thread/vmlock.c", "thread/pthread_self.c",
    "thread/pthread_equal.c", "thread/pthread_once.c",
    "thread/pthread_setcancelstate.c", "thread/pthread_testcancel.c",
    "thread/default_attr.c", "thread/lock_ptc.c", "misc/getauxval.c",
    "linux/sysinfo.c", "misc/basename.c", "misc/dirname.c",
    "misc/realpath.c", "misc/uname.c", "misc/ioctl.c", "misc/getrlimit.c",
    "misc/syscall.c", "network/htonl.c", "network/htons.c", "network/ntohl.c",
    "network/ntohs.c", "network/inet_addr.c", "network/inet_aton.c",
    "network/inet_ntoa.c", "network/inet_pton.c", "network/inet_ntop.c",
    # (tempnam, which the movies' FFmpeg pulls in through libavutil's temporary
    # files, is built from this one with __randname)
    "temp/__randname.c",
]
MUSL_THREAD_PREFIXES = (
    "pthread_attr_", "pthread_cond", "pthread_mutex", "pthread_rwlock",
    "pthread_spin", "sem_",
)
# replaced by the guest runtime (port/android/guest/runtime)
MUSL_EXCLUDE = {
    "env/__stack_chk.c", "env/__init_tls.c", "env/__libc_start_main.c",
    "env/__reset_tls.c", "malloc/oldmalloc", "thread/pthread_create.c",
    # unused, and its compiler barrier is an inline assembly statement
    "string/explicit_bzero.c",
    # eight bytes at a time (guest_string.c)
    "string/memcmp.c",
}
# game files that call variadic functions without a prototype in scope, which
# only works under x86's calling convention (tools/android_abi_check.py): the
# manifest's variadic-prototypes tag (the Switch's build reads this name)
VARIADIC_PROTOTYPE_FILES = {path.as_posix() for path in manifest().tagged("variadic-prototypes")}

HOST_LIBRARIES = ["SDL3", "GLESv3", "EGL", "log", "android", "m", "dl"]


def _quote(path: Any) -> str:
    text = str(path).replace(os.sep, "/")
    return f'"{text}"' if " " in text else text


def _find_ndk() -> Optional[Path]:
    for variable in ("ANDROID_NDK_HOME", "ANDROID_NDK_ROOT", "ANDROID_NDK"):
        if os.environ.get(variable) and Path(os.environ[variable]).is_dir():
            return Path(os.environ[variable])
    for variable in ("ANDROID_HOME", "ANDROID_SDK_ROOT"):
        sdk = os.environ.get(variable)
        if sdk and (Path(sdk) / "ndk").is_dir():
            versions = sorted((Path(sdk) / "ndk").iterdir())
            if versions:
                return versions[-1]
    for sdk in (Path.home() / "Android/Sdk", Path("/opt/android-sdk")):
        if (sdk / "ndk").is_dir():
            versions = sorted((sdk / "ndk").iterdir())
            if versions:
                return versions[-1]
    return None


def ndk_toolchain(ndk: Path) -> Optional[Path]:
    """the NDK's LLVM toolchain for this computer (toolchains/llvm/prebuilt/<host>), or None"""
    prebuilt = ndk / "toolchains" / "llvm" / "prebuilt"
    host_tag = os.environ.get("ANDROID_NDK_HOST_TAG", "")
    if not host_tag:
        if sys.platform == "darwin":
            host_tag = "darwin-x86_64"
        elif os.name == "nt":
            host_tag = "windows-x86_64"
        else:
            host_tag = "linux-x86_64"
    if not (prebuilt / host_tag).is_dir():
        # an NDK that names its host folder differently: take the one there is
        tags = sorted(entry.name for entry in prebuilt.iterdir() if entry.is_dir()) if prebuilt.is_dir() else []
        if not tags:
            return None
        host_tag = tags[0]
    return prebuilt / host_tag


def check_sdl_commit(directory: Path) -> None:
    """SDL3's clone refused unless its tag is still the pinned commit."""
    commit = subprocess.run(["git", "-C", str(directory), "rev-parse", "HEAD"], capture_output=True, text=True,
                            check=True).stdout.strip()
    if commit != SDL_COMMIT:
        shutil.rmtree(directory)
        raise SystemExit(f"SDL3 {SDL_TAG} is {commit}, not the pinned {SDL_COMMIT}")


# (a download or clone tried this many times, FETCH_RETRY_SECONDS apart: a
# server that drops one connection, as CI meets now and then, doesn't take
# the Android targets out of the build)
FETCH_ATTEMPTS = 3
FETCH_RETRY_SECONDS = 10


def _fetch(command: List[str], leftover: Optional[Path] = None) -> None:
    """command run until it succeeds, FETCH_ATTEMPTS times at most; leftover
    (a clone's folder) removed after a failed try"""
    for attempt in range(1, FETCH_ATTEMPTS + 1):
        try:
            subprocess.run(command, check=True)
            return
        except subprocess.CalledProcessError:
            if leftover is not None and leftover.exists():
                shutil.rmtree(leftover, ignore_errors=True)
            if attempt == FETCH_ATTEMPTS:
                raise
            print(f"{command[0]} failed (try {attempt} of {FETCH_ATTEMPTS}): trying again in {FETCH_RETRY_SECONDS} s",
                  file=sys.stderr)
            time.sleep(FETCH_RETRY_SECONDS)


def fetch_third_party() -> None:
    """Download musl and SDL3 (configure time, once)."""
    THIRD_PARTY.mkdir(parents=True, exist_ok=True)
    if not MUSL_DIR.is_dir():
        archive = THIRD_PARTY / f"musl-{MUSL_VERSION}.tar.gz"
        for url in (MUSL_URL,) + MUSL_MIRRORS:
            print(f"Downloading {url}")
            try:
                _fetch(["curl", "-sSfL", "--connect-timeout", "30", "--max-time", "300", "-o", str(archive), url])
            except subprocess.CalledProcessError:
                if url == MUSL_MIRRORS[-1]:
                    raise
                print(f"{url} could not be reached: trying the next copy", file=sys.stderr)
                continue
            digest = hashlib.sha256(archive.read_bytes()).hexdigest()
            if digest != MUSL_SHA256:
                archive.unlink()
                raise SystemExit(f"{url}: SHA-256 {digest}, not the pinned {MUSL_SHA256}")
            break
        subprocess.run(["tar", "xzf", archive.name], cwd=THIRD_PARTY, check=True)
        archive.unlink()
    if not SDL_DIR.is_dir():
        print(f"Cloning SDL3 {SDL_TAG}")
        _fetch(["git", "clone", "-q", "--depth", "1", "--branch", SDL_TAG, SDL_URL, str(SDL_DIR)], SDL_DIR)
        check_sdl_commit(SDL_DIR)
    apply_sdl_patch(SDL_ANDROID_MOUSE_PATCH)


def apply_sdl_patch(patch: Path) -> None:
    """A patch to SDL3's clone, once (a clone that has it already is left alone)."""
    applied = subprocess.run(["git", "-C", str(SDL_DIR), "apply", "--reverse", "--check", str(patch.resolve())],
                             stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    if applied.returncode != 0:
        subprocess.run(["git", "-C", str(SDL_DIR), "apply", str(patch.resolve())], check=True)


def fetch_vulkan_third_party(validation: bool = False) -> None:
    """Download glslang, libadrenotools and, if asked, the validation layer (configure time, once):
    the Vulkan renderer's (port/android/VULKAN.md)."""
    THIRD_PARTY.mkdir(parents=True, exist_ok=True)
    if not GLSLANG_DIR.is_dir():
        print(f"Cloning glslang {GLSLANG_TAG}")
        subprocess.run(["git", "clone", "-q", "--depth", "1", "--branch", GLSLANG_TAG, GLSLANG_URL,
                        str(GLSLANG_DIR)], check=True)
        fetched = subprocess.run(["git", "-C", str(GLSLANG_DIR), "rev-parse", "HEAD"], check=True,
                                 capture_output=True, text=True).stdout.strip()
        if fetched != GLSLANG_COMMIT:
            # (not kept: a folder there is taken for a finished one at the next configure)
            shutil.rmtree(GLSLANG_DIR, ignore_errors=True)
            sys.exit(f"glslang {GLSLANG_TAG} is commit {fetched}, not {GLSLANG_COMMIT} as pinned: not used")
    if not ADRENOTOOLS_DIR.is_dir():
        print(f"Cloning libadrenotools {ADRENOTOOLS_COMMIT[:8]}")
        try:
            subprocess.run(["git", "clone", "-q", ADRENOTOOLS_URL, str(ADRENOTOOLS_DIR)], check=True)
            subprocess.run(["git", "-C", str(ADRENOTOOLS_DIR), "checkout", "-q", ADRENOTOOLS_COMMIT], check=True)
            subprocess.run(["git", "-C", str(ADRENOTOOLS_DIR), "submodule", "update", "--init", "-q"], check=True)
        except (subprocess.CalledProcessError, OSError):
            # a half-made folder would be taken for a finished one at the next configure
            shutil.rmtree(ADRENOTOOLS_DIR, ignore_errors=True)
            raise
    _patch_adrenotools()
    if validation and not VALIDATION_DIR.is_dir():
        print(f"Downloading {VALIDATION_URL}")
        archive = THIRD_PARTY / "vulkan-validation.tar.gz"
        VALIDATION_DIR.mkdir(parents=True)
        subprocess.run(["curl", "-sSfL", "-o", str(archive), VALIDATION_URL], check=True)
        subprocess.run(["tar", "xzf", str(archive.resolve()), "-C", str(VALIDATION_DIR)], check=True)
        archive.unlink()


def _patch_adrenotools() -> None:
    """Applies port/android/vulkan/adrenotools.patch to the fetched libadrenotools, again whenever the patch
    changes: the sources are put back to the pinned commit first. The applied patch's text is kept beside
    them to compare with."""
    patch = VULKAN_DIR / "adrenotools.patch"
    applied = ADRENOTOOLS_DIR / ".halo_applied.patch"
    wanted = patch.read_text()
    if applied.is_file() and applied.read_text() == wanted:
        return
    print("Applying adrenotools.patch to libadrenotools")
    subprocess.run(["git", "-C", str(ADRENOTOOLS_DIR), "checkout", "-q", "--", "."], check=True)
    subprocess.run(["git", "-C", str(ADRENOTOOLS_DIR), "apply", str(patch.resolve())], check=True)
    applied.write_text(wanted)


def vulkan_rules(n: Writer, name: str, ndk: Path, build: Path, jni_dir: Path, validation: bool) -> List[Path]:
    """The Vulkan renderer's libraries, built with the NDK's CMake toolchain and staged into the app's
    native library folder: glslang (dlopen-ed by host_vk_shaders.c), libadrenotools and its hooks
    (host_vk_driver.c) and, only when asked for, the validation layer (a debuggable app's loader
    finds a layer in the app's own native library folder). Returns the staged files."""
    glslang_build = build / "glslang-build"
    libglslang = glslang_build / "libhalo_glslang.so"
    n.rule(
        name=f"{name}_glslang",
        command=(f"cmake -S {VULKAN_DIR}/glslang -B {glslang_build} -G Ninja "
                 f"-DGLSLANG_SOURCE={GLSLANG_DIR.resolve()} "
                 f"-DCMAKE_TOOLCHAIN_FILE={ndk}/build/cmake/android.toolchain.cmake "
                 f"-DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-{ANDROID_API} -DCMAKE_BUILD_TYPE=Release "
                 f"-DANDROID_STL=c++_static "
                 f"> {build}/glslang-configure.log && ninja -C {glslang_build} halo_glslang "
                 f"> {build}/glslang-build.log"),
        description=f"{name.upper()} GLSLANG",
        pool="console",
    )
    n.build(outputs=libglslang, rule=f"{name}_glslang",
            implicit=[GLSLANG_DIR / "CMakeLists.txt", VULKAN_DIR / "glslang" / "CMakeLists.txt"])

    adrenotools_build = build / "adrenotools-build"
    adrenotools_built = [adrenotools_build / "libadrenotools.so"] + [
        adrenotools_build / "src" / "hook" / hook for hook in ADRENOTOOLS_HOOKS]
    n.rule(
        name=f"{name}_adrenotools",
        command=(f"cmake -S {ADRENOTOOLS_DIR} -B {adrenotools_build} -G Ninja "
                 f"-DCMAKE_TOOLCHAIN_FILE={ndk}/build/cmake/android.toolchain.cmake "
                 f"-DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-{ANDROID_API} -DCMAKE_BUILD_TYPE=Release "
                 f"-DBUILD_SHARED_LIBS=ON -DCMAKE_SHARED_LINKER_FLAGS=-Wl,-z,max-page-size=16384 "
                 f"> {build}/adrenotools-configure.log && ninja -C {adrenotools_build} "
                 # CMake leaves its outputs alone when nothing in them changed, so they are touched: otherwise a
                 # touched input (the patch applied again) would leave them older than it at every build
                 f"> {build}/adrenotools-build.log && touch $out"),
        description=f"{name.upper()} ADRENOTOOLS",
        pool="console",
    )
    # one rule makes all five files
    n.build(outputs=adrenotools_built, rule=f"{name}_adrenotools",
            implicit=[ADRENOTOOLS_DIR / "CMakeLists.txt", VULKAN_DIR / "adrenotools.patch"])

    n.rule(name=f"{name}_vulkan_copy", command="cp $in $out", description=f"{name.upper()} STAGE $out")
    staged = [jni_dir / "libhalo_glslang.so"]
    n.build(outputs=staged[0], rule=f"{name}_vulkan_copy", inputs=libglslang)
    for built in adrenotools_built:
        n.build(outputs=jni_dir / built.name, rule=f"{name}_vulkan_copy", inputs=built)
        staged.append(jni_dir / built.name)
    staged_layer = jni_dir / "libVkLayer_khronos_validation.so"
    if validation:
        layer = (VALIDATION_DIR / f"android-binaries-{VALIDATION_VERSION}" / "arm64-v8a"
                 / "libVkLayer_khronos_validation.so")
        n.build(outputs=staged_layer, rule=f"{name}_vulkan_copy", inputs=layer)
        staged.append(staged_layer)
    elif staged_layer.exists():
        staged_layer.unlink()
    return staged


def _musl_sources() -> List[Path]:
    src = MUSL_DIR / "src"
    result = set()
    for directory in MUSL_DIRECTORIES:
        for path in (src / directory).glob("*.c"):
            result.add(path)
    for name in MUSL_FILES:
        result.add(src / name)
    for path in (src / "thread").glob("*.c"):
        if path.name.startswith(MUSL_THREAD_PREFIXES):
            result.add(path)
    sources = []
    for path in sorted(result):
        relative = path.relative_to(src).as_posix()
        if relative in MUSL_EXCLUDE or any(relative.startswith(e + "/") for e in MUSL_EXCLUDE):
            continue
        sources.append(path)
    return sources


def android_configure_inputs() -> List[Path]:
    return [Path(__file__), SDL_ANDROID_MOUSE_PATCH, PORT_DIR / "guest" / "runtime", PORT_DIR / "host",
            LINUX_DIR / "src", *hud_configure_inputs(), *modules_configure_inputs()]


def generate_android_build(n: Writer, sln: Any) -> None:
    config_path = LINUX_DIR / "port.json"
    if not config_path.is_file() or not (PORT_DIR / "host").is_dir():
        return
    ndk = Path(sln.android_ndk) if getattr(sln, "android_ndk", None) else _find_ndk()
    if not ndk or not ndk.is_dir():
        n.comment("Android build: no NDK found (set ANDROID_NDK_HOME or pass --android-ndk)")
        return
    try:
        fetch_third_party()
    except (subprocess.CalledProcessError, OSError) as error:
        print(f"Android build disabled: cannot fetch musl/SDL3 ({error})", file=sys.stderr)
        n.comment(f"Android build: cannot fetch musl/SDL3 ({error})")
        return
    import json
    config: Dict[str, Any] = json.loads(config_path.read_text(encoding="utf-8"))

    toolchain = ndk_toolchain(ndk)
    if not toolchain:
        n.comment("Android build: the NDK has no LLVM toolchain")
        return
    sysroot_include = toolchain / "sysroot" / "usr" / "include"
    host_cc = toolchain / "bin" / f"aarch64-linux-android{ANDROID_API}-clang"
    ndk_bin = toolchain / "bin"
    guest_cc = getattr(sln, "android_guest_cc", None) or "clang"

    guest_dir = BUILD / "guest"
    obj_dir = guest_dir / "obj"
    gen_dir = guest_dir / "gen"
    libc_include = guest_dir / "libc_include"
    libc_internal = guest_dir / "libc_internal"
    gl_include = guest_dir / "gl_include"
    arch = PORT_DIR / "guest" / "libc" / "arch" / "arm64_32"
    semantics_header = Path("build/linux/halo_msvc_semantics.h")
    platform_semantics_header = Path("build/linux/platform_msvc_semantics.h")
    prefix_header = LINUX_DIR / "include" / "halo_linux_prefix.h"
    image = BUILD / "halo_guest.elf"
    sdl_build = BUILD / "sdl3-build"
    libsdl = sdl_build / "libSDL3.so"
    jni_dir = BUILD / "jniLibs" / "arm64-v8a"
    libmain = jni_dir / "libmain.so"
    assets_dir = BUILD / "assets"
    python = "$python"

    n.comment("Android build (ninja android); see port/android/README.md")
    n.variable("android_guest_cc", guest_cc)
    n.variable("android_host_cc", str(host_cc))
    n.variable("android_ndk_bin", str(ndk_bin))

    # ---------- generated headers and sources

    alltypes = libc_include / "bits" / "alltypes.h"
    syscall_h = libc_include / "bits" / "syscall.h"
    version_h = libc_internal / "version.h"
    n.rule(
        name="android_alltypes",
        command=f"sed -f {MUSL_DIR}/tools/mkalltypes.sed $in > $out",
        description="ANDROID MUSL $out",
    )
    n.build(outputs=alltypes, rule="android_alltypes",
            inputs=[arch / "bits" / "alltypes.h.in", MUSL_DIR / "include" / "alltypes.h.in"])
    n.rule(
        name="android_syscall_h",
        command="cp $in $out && sed -n -e s/__NR_/SYS_/p < $in >> $out",
        description="ANDROID MUSL $out",
    )
    n.build(outputs=syscall_h, rule="android_syscall_h", inputs=arch / "bits" / "syscall.h.in")
    n.rule(
        name="android_version_h",
        command=f"echo '#define VERSION \"{MUSL_VERSION}\"' > $out",
        description="ANDROID MUSL $out",
    )
    n.build(outputs=version_h, rule="android_version_h")

    # the NDK's OpenGL ES headers (C declarations only) for the guest
    gl_stamp = gl_include / "stamp"
    n.rule(
        name="android_gl_include",
        command=(f"mkdir -p {gl_include} && ln -sfn {sysroot_include}/GLES2 {gl_include}/GLES2 && "
                 f"ln -sfn {sysroot_include}/GLES3 {gl_include}/GLES3 && "
                 f"ln -sfn {sysroot_include}/KHR {gl_include}/KHR && touch $out"),
        description="ANDROID GL HEADERS",
    )
    n.build(outputs=gl_stamp, rule="android_gl_include")

    guest_gl_c = gen_dir / "guest_gl.c"
    gl_imports = gen_dir / "gl_imports.list"
    n.rule(
        name="android_gl_stubs",
        command=(f"{python} tools/android_gl_stubs.py {LINUX_DIR}/src/gl.h {sysroot_include}/GLES3/gl32.h "
                 f"{sysroot_include}/GLES2/gl2ext.h {guest_gl_c} {gl_imports}"),
        description="ANDROID GL STUBS",
    )
    n.build(outputs=[guest_gl_c, gl_imports], rule="android_gl_stubs",
            implicit=[Path("tools/android_gl_stubs.py"), LINUX_DIR / "src" / "gl.h"])

    guest_posix_c = gen_dir / "guest_posix.c"
    posix_imports = gen_dir / "posix_imports.list"
    n.rule(
        name="android_posix_stubs",
        command=(f"{python} tools/android_posix_stubs.py {LINUX_DIR}/src/posix.h {LINUX_DIR}/src/browser_http.h "
                 f"{guest_posix_c} {posix_imports}"),
        description="ANDROID POSIX STUBS",
    )
    n.build(outputs=[guest_posix_c, posix_imports], rule="android_posix_stubs",
            implicit=[Path("tools/android_posix_stubs.py"), LINUX_DIR / "src" / "posix.h",
                      LINUX_DIR / "src" / "browser_http.h"])

    imports_s = gen_dir / "imports.s"
    host_table_c = BUILD / "host" / "host_import_table.c"
    host_imports_list = PORT_DIR / "host_imports.list"
    n.rule(
        name="android_imports",
        command=f"{python} tools/android_imports.py --host-table {host_table_c} {imports_s} $in",
        description="ANDROID IMPORTS",
    )
    n.build(outputs=[imports_s, host_table_c], rule="android_imports",
            inputs=[host_imports_list, posix_imports, gl_imports],
            implicit=[Path("tools/android_imports.py")])

    generated_headers = [*xdk_headers(), alltypes, syscall_h, version_h, gl_stamp,
                         semantics_header, platform_semantics_header]

    # ---------- the movies' decoder: FFmpeg for the guest's ABI

    # The guest plays the movies through the game's own entry points
    # (port/linux/src/bink_ffmpeg.c) over FFmpeg, as the Linux build does; the
    # libraries have to be built for the guest's ABI (ILP32 AArch64, the port's
    # musl), which tools/android_ffmpeg.py does. With --without-ffmpeg the guest
    # keeps the stubs, as upstream, and the game skips the movies.
    ffmpeg_guest = BUILD / "ffmpeg-guest"
    ffmpeg_archives: List[Path] = []
    ffmpeg_stamp: Optional[Path] = None
    if getattr(sln, "with_ffmpeg", True):
        ffmpeg_archives = [ffmpeg_guest / "build" / library / f"{library}.a"
                           for library in ("libavformat", "libavcodec", "libswscale",
                                           "libswresample", "libavutil")]
        n.rule(
            name="android_ffmpeg",
            command=f"$python tools/android_ffmpeg.py {ffmpeg_guest} --ndk {ndk}",
            description="ANDROID FFMPEG (the guest's movies)",
            restat=True,
            pool="console",
        )
        ffmpeg_stamp = ffmpeg_guest / "ffmpeg.stamp"
        n.build(outputs=[*ffmpeg_archives, ffmpeg_stamp], rule="android_ffmpeg",
                implicit=[Path("tools/android_ffmpeg.py"), alltypes, syscall_h, version_h])

    # ---------- guest compilation: C -> Darwin assembly -> ELF assembly -> object

    n.rule(
        name="android_guest_cc",
        command=(f"{compile_launcher(sln)}$android_guest_cc -MMD -MF $out.d $cflags -S $in -o $out.darwin.s && "
                 f"{python} tools/android_asm_convert.py $out.darwin.s $out.s && "
                 f"$android_guest_cc --target=aarch64-linux-android -c $out.s -o $out"),
        description="ANDROID CC $out",
        depfile="$out.d",
        deps="gcc",
    )
    n.rule(
        name="android_guest_as",
        command="$android_guest_cc --target=aarch64-linux-android -c $in -o $out",
        description="ANDROID AS $out",
    )

    # (the guest's own <sys/cdefs.h>, port/android/guest/compat: clang's headers
    # want it and musl has none; searched after the rest, so it stands in only
    # where nothing else does)
    compat_include = PORT_DIR / "guest" / "compat" / "include"
    libc_includes = [
        f"-isystem {libc_include}", f"-isystem {arch}", f"-isystem {MUSL_DIR}/arch/generic",
        f"-isystem {MUSL_DIR}/include", f"-idirafter {compat_include}",
    ]
    # (the game browser, the game list and dedicated servers, as every other
    # build has them: HALO_GAME_BROWSER, configure.py; and Halo PC's Custom
    # Edition maps, linux_build.py CUSTOM_EDITION_DEFINES)
    guest_abi = " ".join(GUEST_ABI_FLAGS + (["-DHALO_RELEASE"] if getattr(sln, "port_release", False) else [])
                         + game_browser_defines(sln) + CUSTOM_EDITION_DEFINES + MODS_DEFINES)
    guest_code = " ".join(GUEST_CODE_FLAGS)
    # (the movies' FFmpeg, when this build has it: its headers and libraries are
    # built first, so a source that includes them compiles against them)
    tool_implicit = [Path("tools/android_asm_convert.py"), *generated_headers]
    if ffmpeg_stamp:
        tool_implicit.append(ffmpeg_stamp)
    # profile-guided optimisation with the Linux build's profile (committed,
    # or trained by the Linux build with --pgo=train): the game and platform
    # code are the same, and functions that differ simply go without
    profile = pgo_profile(sln, LINUX_PROFILE if pgo_mode(sln) == "train" else None, [LINUX_PROFILE], guest_cc)
    profile_flags = " ".join(profile_use_flags(profile))
    if profile:
        tool_implicit.append(profile)

    def guest_object(source: Path, cflags: str, prefix: str = "") -> Path:
        obj = obj_dir / prefix / Path(str(source).lstrip("/")).with_suffix(".o")
        if str(source).startswith(str(BUILD)):
            obj = obj_dir / prefix / source.relative_to(BUILD).with_suffix(".o")
        n.build(outputs=obj, rule="android_guest_cc", inputs=source, implicit=tool_implicit,
                variables={"cflags": cflags})
        return obj

    # musl
    musl_cflags = " ".join([
        guest_abi, "-std=c99", "-ffreestanding", "-fno-common", "-D_XOPEN_SOURCE=700", "-w",
        f"-I{arch}", f"-I{MUSL_DIR}/arch/generic", f"-I{libc_internal}",
        f"-I{PORT_DIR}/guest/libc/src_include", f"-I{MUSL_DIR}/src/include",
        f"-I{MUSL_DIR}/src/internal", f"-I{libc_include}", f"-I{MUSL_DIR}/include",
    ])
    musl_objects = [guest_object(source, musl_cflags, "musl") for source in _musl_sources()]
    libguestc = guest_dir / "libguestc.a"
    n.rule(
        name="android_ar",
        command="rm -f $out && $android_ndk_bin/llvm-ar rcs $out @$out.rsp",
        description="ANDROID AR $out",
        rspfile="$out.rsp",
        rspfile_content="$in_newline",
    )
    n.build(outputs=libguestc, rule="android_ar", inputs=musl_objects)

    # the game
    objects: List[Path] = []
    game_flags = [
        "-std=gnu89", "-D__STRICT_ANSI__", "-w",
        "-Wno-error=incompatible-pointer-types",
        "-Wno-error=incompatible-function-pointer-types",
        "-Wno-error=int-conversion",
        "-Wno-error=implicit-function-declaration",
        "-Wno-error=implicit-int",
        "-Wno-error=return-type",
    ]
    game_cflags = " ".join([
        guest_abi, guest_code, " ".join(game_flags), profile_flags,
        f"-include {prefix_header}", f"-include {semantics_header}",
        f"-I{LINUX_DIR}/include",
        # the headers of the port's own game units (port/linux/game), for the
        # game sources that call them
        f"-iquote {Path(config['game_sources'])}",
        game_defines_and_includes(config), *libc_includes, f"-idirafter {XDK_INCLUDE}",
    ])
    modules = manifest()
    for source in game_sources(config):
        cflags = game_cflags
        if modules.has(source, "variadic-prototypes"):
            cflags += f" -include {PORT_DIR}/include/halo_android_variadic_prototypes.h"
        objects.append(guest_object(source, cflags))
    for source in modules.units("port-game"):
        objects.append(guest_object(source, game_cflags))
    # the dedicated server's director, with the game browser (port/linux/host)
    if getattr(sln, "game_browser", False):
        for source in director_sources():
            objects.append(guest_object(source, game_cflags))

    # the platform layer shared with Linux, and the guest runtime
    platform_cflags = " ".join([
        guest_abi, guest_code, "-std=gnu11", "-D_GNU_SOURCE", "-DHALO_LINUX_PLATFORM_LAYER", "-w", profile_flags,
        f"-include {prefix_header}", f"-include {platform_semantics_header}",
        f"-I{LINUX_DIR}/src", f"-I{LINUX_DIR}/include", f"-I{PORT_DIR}/guest/runtime",
        f"-I{PORT_DIR}/include", f"-I{TOML_DIR}", f"-I{EXPAT_DIR}", f"-I{KCP_DIR}", f"-I{QRCODEGEN_DIR}", f"-I{MONOCYPHER_DIR}",
        f"-I{ZLIB_DIR}", "-Isource -Isource/cseries",
        f"-I{SDL_DIR}/include", f"-I{gl_include}", *libc_includes, f"-idirafter {XDK_INCLUDE}",
        # the movies (bink_ffmpeg.c), when this build has them: FFmpeg behind the
        # game's own entry points
        *(["-DHALO_BINK_FFMPEG", f"-I{ffmpeg_guest}/src", f"-I{ffmpeg_guest}/build"]
          if ffmpeg_stamp else []),
    ])
    # (the platform layer: the manifest's platform set, but the host-abi
    # units, which the host has, and android-host-only's memory_watch.c,
    # which guest_memory_watch.c replaces. The overlay's fonts are plain C,
    # drawn in the guest with the overlay: stb_truetype; the fonts,
    # tools/embed_assets.py --fonts)
    for source in modules.units("platform"):
        if modules.has(source, "stb"):
            objects.append(guest_object(source, f"{platform_cflags} -I{STB_DIR}"))
            continue
        if modules.has(source, "host-abi") or modules.has(source, "android-host-only"):
            continue
        if modules.has(source, "version"):
            # (the version and the build's identity, as the other ports'
            # have them; the app's own version is build.gradle's, the same)
            objects.append(guest_object(source, f"{platform_cflags} "
                                                f"{updater_defines(getattr(sln, 'port_release', False))}"))
            continue
        objects.append(guest_object(source, platform_cflags))
    # the high-res HUD's textures (port/assets/hud; port/linux/src/hud_hires.c)
    for source in (hud_assets_build(n, "android", gen_dir / "hud_hires_assets.c")
                   + ui_fonts_build(n, "android", gen_dir / "ui_fonts.c", sln, prompt_fonts="steam_controller")):
        objects.append(guest_object(source, platform_cflags))
    # the settings file's parser (port/third_party/tomlc17)
    objects.append(guest_object(TOML_DIR / "tomlc17.c", platform_cflags))
    # the menus' XML parser (port/third_party/expat; menu_files.c)
    for name in EXPAT_SOURCES:
        objects.append(guest_object(EXPAT_DIR / name, platform_cflags))
    # internet play's reliable streams (port/third_party/kcp; p2p.c)
    objects.append(guest_object(KCP_DIR / "ikcp.c", platform_cflags))
    # Link Profile's QR code (port/third_party/qrcodegen; browser.c)
    objects.append(guest_object(QRCODEGEN_DIR / "qrcodegen.c", platform_cflags))
    # internet play's signatures, for public games' listings
    # (port/third_party/monocypher; p2p_crypto.c)
    for name in ("monocypher.c", "monocypher-ed25519.c"):
        objects.append(guest_object(MONOCYPHER_DIR / name, platform_cflags))
    # the port's zlib
    for name in ZLIB_SOURCES:
        # (not the CPU's CRC32 instructions, which the guest's assembly step
        # is not told it may use)
        objects.append(guest_object(ZLIB_DIR / name, " ".join([platform_cflags, *ZLIB_DEFINES,
                                                               "-U__ARM_FEATURE_CRC32"])))
    # the game's sin, pow and the rest, the same on every port
    # (port/include/halo_math.h)
    musl_math_cflags = " ".join([
        guest_abi, "-std=gnu11", "-w", profile_flags, *libc_includes, f"-I{MUSL_MATH_DIR}/include",
        f"-include {MUSL_MATH_DIR}/include/libm.h",
    ])
    for source in musl_math_sources():
        objects.append(guest_object(source, musl_math_cflags))
    runtime_internal_cflags = " ".join([
        guest_abi, "-std=c99", "-ffreestanding", "-fno-common", "-D_XOPEN_SOURCE=700", "-D_GNU_SOURCE",
        f"-I{PORT_DIR}/guest/runtime", f"-I{PORT_DIR}/include",
        f"-I{arch}", f"-I{MUSL_DIR}/arch/generic", f"-I{libc_internal}",
        f"-I{PORT_DIR}/guest/libc/src_include", f"-I{MUSL_DIR}/src/include",
        f"-I{MUSL_DIR}/src/internal", f"-I{libc_include}", f"-I{MUSL_DIR}/include",
    ])
    runtime_cflags = " ".join([
        guest_abi, guest_code, "-std=gnu11", "-D_GNU_SOURCE",
        f"-I{PORT_DIR}/guest/runtime", f"-I{PORT_DIR}/include", f"-I{LINUX_DIR}/src",
        f"-I{SDL_DIR}/include", f"-I{gl_include}", *libc_includes,
    ])
    for source in modules.units("android-guest"):
        if modules.has(source, "runtime-internal"):
            objects.append(guest_object(source, runtime_internal_cflags))
        elif modules.has(source, "platform-flags"):
            objects.append(guest_object(source, platform_cflags))
        else:
            objects.append(guest_object(source, runtime_cflags))
    objects.append(guest_object(guest_gl_c, runtime_cflags))
    objects.append(guest_object(guest_posix_c, runtime_cflags))
    imports_o = obj_dir / "gen" / "imports.o"
    n.build(outputs=imports_o, rule="android_guest_as", inputs=imports_s)
    objects.append(imports_o)

    # ---------- the guest image

    linker_script = PORT_DIR / "guest" / "guest.ld"
    n.rule(
        name="android_guest_link",
        command=(f"$android_ndk_bin/ld.lld -m aarch64linux -static -nostdlib -T {linker_script} "
                 f"-Map $out.map -o $out @$out.rsp {libguestc} "
                 "$$($android_host_cc -print-libgcc-file-name)"),
        description="ANDROID LINK $out",
        rspfile="$out.rsp",
        rspfile_content="$in_newline",
    )
    n.build(outputs=image, rule="android_guest_link",
            inputs=[*objects, *ffmpeg_archives], implicit=[libguestc, linker_script])

    # ---------- SDL3

    n.rule(
        name="android_sdl3",
        command=(f"cmake -S {SDL_DIR} -B {sdl_build} -G Ninja "
                 f"-DCMAKE_TOOLCHAIN_FILE={ndk}/build/cmake/android.toolchain.cmake "
                 f"-DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-{ANDROID_API} -DCMAKE_BUILD_TYPE=Release "
                 f"-DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TEST_LIBRARY=OFF -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF "
                 # 16 KB pages (Android 15 and later), as the host library
                 f"-DCMAKE_SHARED_LINKER_FLAGS=-Wl,-z,max-page-size=16384 "
                 f"> {BUILD}/sdl3-configure.log && ninja -C {sdl_build} > {BUILD}/sdl3-build.log"),
        description="ANDROID SDL3",
        pool="console",
    )
    n.build(outputs=libsdl, rule="android_sdl3", implicit=[SDL_DIR / "CMakeLists.txt"])

    # ---------- the host library

    host_objects: List[Path] = []
    host_obj_dir = BUILD / "host" / "obj"
    n.rule(
        name="android_host_cc",
        command="$android_host_cc -MMD -MF $out.d $cflags -c $in -o $out",
        description="ANDROID HOST CC $out",
        depfile="$out.d",
        deps="gcc",
    )
    host_cflags = " ".join([
        "-O2", "-g", "-fPIC", "-Wall", "-Wno-unused-function", "-D_GNU_SOURCE",
        f"-I{PORT_DIR}/include", f"-I{PORT_DIR}/host", f"-I{SDL_DIR}/include", f"-I{LINUX_DIR}/src",
        f"-I{TOML_DIR}",
    ])
    # (not the Vulkan renderer's backend, host_vk*.c: the native 64-bit app's, tools/android64_build.py)
    host_sources = modules.units("android-host", without=["vulkan"]) + [
        modules.find("posix_files.c"), modules.find("posix_net.c"),
        modules.find("posix_mcc_preview.c"),
        # the phone's gyroscope's filter (host_touch.c)
        modules.find("gyro_aim.c"),
        # the app reads debug.sample_seconds from config.toml (host_main.c)
        TOML_DIR / "tomlc17.c",
    ]
    for source in host_sources:
        obj = host_obj_dir / (source.name + ".o")
        n.build(outputs=obj, rule="android_host_cc", inputs=source, variables={"cflags": host_cflags})
        host_objects.append(obj)
    # internet play's UPnP (posix_upnp.c, with port/third_party/miniupnpc),
    # as the other posix_*.c in the host
    miniupnpc_cflags = " ".join([host_cflags, f"-I{MINIUPNPC_DIR / 'include'}", f"-I{MINIUPNPC_DIR / 'src'}",
                                 *MINIUPNPC_DEFINES])
    for source in [modules.find("posix_upnp.c"), *miniupnpc_sources()]:
        obj = host_obj_dir / ("miniupnpc_" + source.name + ".o" if source.parent.parent == MINIUPNPC_DIR
                              else source.name + ".o")
        n.build(outputs=obj, rule="android_host_cc", inputs=source,
                variables={"cflags": miniupnpc_cflags + (" -w" if source.name != "posix_upnp.c" else "")})
        host_objects.append(obj)
    # the game list's requests (posix_browser.c, with port/third_party/mbedtls
    # and Android's certificate authorities), as the other posix_*.c in the
    # host
    if getattr(sln, "game_browser", False):
        mbedtls_cflags = " ".join([host_cflags, *game_browser_defines(sln), f"-I{MBEDTLS_DIR / 'include'}"])
        for source in [modules.find("posix_browser.c"), *sorted((MBEDTLS_DIR / "library").glob("*.c"))]:
            obj = host_obj_dir / ("mbedtls_" + source.name + ".o" if source.parent.parent == MBEDTLS_DIR
                                  else source.name + ".o")
            n.build(outputs=obj, rule="android_host_cc", inputs=source,
                    variables={"cflags": mbedtls_cflags + (f" -I{MBEDTLS_DIR / 'library'} -w"
                                                           if source.name != "posix_browser.c" else "")})
            host_objects.append(obj)
    table_obj = host_obj_dir / "host_import_table.c.o"
    n.build(outputs=table_obj, rule="android_host_cc", inputs=host_table_c, variables={"cflags": host_cflags})
    host_objects.append(table_obj)
    n.rule(
        name="android_host_link",
        command=(f"$android_host_cc -shared -o $out $in -L{sdl_build} "
                 + " ".join(f"-l{lib}" for lib in HOST_LIBRARIES)
                 + " -Wl,-z,max-page-size=16384 -Wl,--no-undefined"),
        description="ANDROID HOST LINK $out",
    )
    n.build(outputs=libmain, rule="android_host_link", inputs=host_objects, implicit=[libsdl])

    # ---------- staging for Gradle

    staged_sdl = jni_dir / "libSDL3.so"
    staged_image = assets_dir / "halo_guest.elf"
    n.rule(name="android_copy", command="cp $in $out", description="ANDROID STAGE $out")
    n.build(outputs=staged_sdl, rule="android_copy", inputs=libsdl)
    n.build(outputs=staged_image, rule="android_copy", inputs=image)
    # internet play's MQTT brokers, in the APK: the app writes them beside
    # config.toml (port/android/host/host_main.c)
    staged_brokers = assets_dir / "brokers.txt"
    n.build(outputs=staged_brokers, rule="android_copy", inputs=Path("port/assets/network/brokers.txt"))
    # the game's license and the notices of everything else built in
    # (tools/third_party_notices.py), in the APK as in every download
    staged_licenses = ninja_notices(n, "android", assets_dir, ["sdl3", *(["ffmpeg"] if getattr(sln, "with_ffmpeg", True) else [])])
    n.build(outputs="android", rule="phony", inputs=[libmain, staged_sdl, staged_image, staged_brokers, *staged_licenses])

    apk = PORT_DIR / "app" / "build" / "outputs" / "apk" / "debug" / "app-debug.apk"
    n.rule(
        name="android_gradle",
        # Gradle leaves the APK alone when its contents would not change
        command=(f"cd {PORT_DIR} && ./gradlew --console=plain -q assembleDebug && "
                 "touch app/build/outputs/apk/debug/app-debug.apk"),
        description="ANDROID GRADLE $out",
        pool="console",
    )
    sdl_mouse_listener = SDL_DIR / "android-project/app/src/main/java/org/libsdl/app/SDLControllerManager.java"
    n.build(outputs=apk, rule="android_gradle", inputs=[libmain, staged_sdl, staged_image, staged_brokers, *staged_licenses],
            implicit=[sdl_mouse_listener])
    n.build(outputs="android_apk", rule="phony", inputs=apk)
    n.newline()
