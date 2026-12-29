"""What the Android builds share: the NDK, SDL3 and the Vulkan renderer's
libraries.

The Android app is the native 64-bit build (tools/android64_build.py,
``ninja android64``). This module finds the NDK and its toolchain, fetches
SDL3 (pinned by tag and commit; ios.yml and tools/macos_build.py read the
same pin) and builds it with the NDK's CMake toolchain file, and fetches and
builds the Vulkan renderer's glslang and libadrenotools.

It also keeps the ILP32 guest's flags and C library lists (GUEST_*, MUSL_*,
VARIADIC_PROTOTYPE_FILES): the game itself no longer builds the guest, but
the Switch port does, and reads them from here, as it reads
port/android/guest, port/android/host_imports.list and the
tools/android_*.py generators.
"""

import os
import shutil
import subprocess
import sys
import time
from pathlib import Path
from typing import List, Optional

from .modules import manifest
from .ninja_syntax import Writer

PORT_DIR = Path("port/android")
BUILD = Path("build/android")
THIRD_PARTY = BUILD / "third_party"
SDL_TAG = "release-3.4.16"
SDL_COMMIT = "fa2c02bb6e21974a89ea9824bc53c9932abe5f9c"
SDL_DIR = THIRD_PARTY / "SDL3"
SDL_URL = "https://github.com/libsdl-org/SDL.git"
# SDL3 as the app links it (sdl3_rules)
ANDROID_SDL = BUILD / "sdl3-build" / "libSDL3.so"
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

# ---------- the ILP32 guest's, which the Switch port builds (its
# port/switch/build.py imports these names): the game's units it adds, its
# C library (musl, its download and the parts taken) and its flags

EXPAT_SOURCES = ("xmlparse.c", "xmlrole.c", "xmltok.c")
# the port's zlib (port/third_party/zlib/zlib_prefixed.h): what inflates the
# maps, the menus' and the HUD's PNGs and the updates, data from anywhere,
# instead of the game's own 1.1.3 (its inflate only, its names prefixed z_)
ZLIB_SOURCES = ("adler32.c", "crc32.c", "inffast.c", "inflate.c", "inftrees.c", "uncompr.c", "zutil.c")
# (its names prefixed, and the one Z_PREFIX leaves, its error messages, which
# the game's zlib names the same)
ZLIB_DEFINES = ("-DZ_PREFIX", "-Dz_errmsg=z_port_errmsg")
MUSL_VERSION = "1.2.5"
MUSL_URL = f"https://musl.libc.org/releases/musl-{MUSL_VERSION}.tar.gz"
# (the same file where musl's own site can't be reached: each is held to
# MUSL_SHA256 all the same)
MUSL_MIRRORS = (
    f"https://deb.debian.org/debian/pool/main/m/musl/musl_{MUSL_VERSION}.orig.tar.gz",
    f"https://sources.buildroot.net/musl/musl-{MUSL_VERSION}.tar.gz",
)
# (the download's SHA-256, when it was pinned)
MUSL_SHA256 = "a9a118bbe84d8764da0ea0d28b3ab3fae8477fc7e4085d90102b8596fc7c75e4"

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
# only works under x86's calling convention: the manifest's
# variadic-prototypes tag, which force-includes
# port/android/include/halo_android_variadic_prototypes.h
VARIADIC_PROTOTYPE_FILES = {path.as_posix() for path in manifest().tagged("variadic-prototypes")}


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
    """Download SDL3 (configure time, once)."""
    THIRD_PARTY.mkdir(parents=True, exist_ok=True)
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


def sdl3_rules(n: Writer, ndk: Path) -> Path:
    """SDL3 built as an arm64-v8a shared library with the NDK's CMake
    toolchain file; returns the library (ANDROID_SDL)."""
    sdl_build = ANDROID_SDL.parent
    n.rule(
        name="android_sdl3",
        command=(f"cmake -S {SDL_DIR} -B {sdl_build} -G Ninja "
                 f"-DCMAKE_TOOLCHAIN_FILE={ndk}/build/cmake/android.toolchain.cmake "
                 f"-DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-{ANDROID_API} -DCMAKE_BUILD_TYPE=Release "
                 f"-DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TEST_LIBRARY=OFF -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF "
                 # 16 KB pages (Android 15 and later), as libmain.so
                 f"-DCMAKE_SHARED_LINKER_FLAGS=-Wl,-z,max-page-size=16384 "
                 f"> {BUILD}/sdl3-configure.log && ninja -C {sdl_build} > {BUILD}/sdl3-build.log"),
        description="ANDROID SDL3",
        pool="console",
    )
    n.build(outputs=ANDROID_SDL, rule="android_sdl3", implicit=[SDL_DIR / "CMakeLists.txt"])
    return ANDROID_SDL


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
