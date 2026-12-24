# Modules: the source manifest

`tools/modules.txt` lists every source file the builds compile, one line each:

    path                                module        set        tags
    port/linux/src/posix_update.c       services      platform   host-abi tls
    port/linux/game/forge.c             modes/forge   port-game
    source/memory/data.c                decomp        game       console-keep-asserts

Every build tool takes its units from it (`tools/modules.py`): the desktop builds (`tools/linux_build.py`, `lp64_build.py` for linux64, macOS and the 64-bit servers, `unix64_build.py` for FreeBSD, `windows_build.py`, `android_build.py`, `android64_build.py`, `server_build.py`), the console ports through `tools/console_build.py`, and the safety net's flags stage, which names each changed unit's module. Before the manifest, the folder a file sat in decided how it compiled (`port/linux/game` the game's ABI, `port/linux/src` the platform layer's, a `posix_` name the host's own). Now the set and tags do, so where a file sits decides nothing.

## The columns

- **module**: the piece of the game the file belongs to, from the modular map: `decomp` (the decompiled game, not split yet), `platform/core`, `render`, `ui`, `content`, `online-core`, `delta`, `mcc`, `modes/forge`, `modes/stubbs`, `server`, and so on. No build reads it yet. It says where the file is going.
- **set**: which units a build compiles it as. Each set compiles the way its folder did before the manifest.

| Set | Was | Compiled as |
|---|---|---|
| `game` | `source/**/*.c` | the decomp's sources |
| `unbuilt` | port.json's `exclude`, and the decomp's C++ and assembly | not compiled (zlib's and libtiff's own programs) |
| `game-cxx` | named in warthog-xbox | the Xbox build's one C++ unit |
| `port-game` | `port/linux/game/*.c` | the port's units that see the game as its sources do |
| `ark` | `port/linux/game/ark/*.c` | the older Project Ark test build, only with `configure.py --ark` |
| `jolt` | `physics_jolt.cpp` | the ragdolls' C face on Rukus (`port/third_party/rukus`), with Jolt's flags |
| `platform` | `port/linux/src/*.c` | the platform layer (tags say which take the host's ABI) |
| `steam-content` | `port/linux/src/steam_content/*.c` | the Steam content client |
| `va-loader` | `port/linux/src/va_loader` | FFmpeg's VA-API loader (an input of FFmpeg's build) |
| `director` | `port/linux/host/*.c` but the server's own | the dedicated server's director, in every build with the game list |
| `server-host`, `server-platform` | the rest of `port/linux/host`, `server/platform` | the dedicated server only |
| `windows`, `windows-pgo` | `port/windows/src`, `port/windows/pgo` | the Windows builds' own |
| `android-host`, `android-guest`, `android64`, `android-glslang` | `port/android/...` | the Android builds' own |
| `macos`, `unix` | `port/macos/src`, `port/unix/src` | the macOS and FreeBSD builds' own |
| `console-game`, `console-https`, `console-link`, `console-reports` | `port/console/...` | what the console ports share |

- **tags**: what a build does differently for one file.

| Tag | Read by | Means |
|---|---|---|
| `host-abi` | Linux, 64-bit, Android | the host's own ABI and C library, no rewrite (was: a `posix_` name) |
| `tls`, `upnp`, `stb`, `vulkan-headers` | Linux, 64-bit, Windows, Android | Mbed TLS's, miniupnpc's, stb's or the Vulkan headers on its include path |
| `version` | every build | the version's defines (`tools/version.py` VERSION_SOURCES) |
| `steam-bridge` | Linux, Windows | the built-in Steam download (`-DHALO_STEAM_CONTENT`) |
| `movies`, `vaapi` | 64-bit, Windows (`movies` only) | FFmpeg's flags |
| `stb-beside` | 64-bit | stb found from its own folder, not the rewritten copy's |
| `windows-headers`, `win32`, `pthreads` | Windows | Windows' own headers without the game's prefix; the pthreads the platform layer has |
| `not-server` | the servers | left out of the dedicated server; `voice` marks voice.c (no Opus without it) |
| `no-lp64` | 64-bit builds | left out (libtiff); the same as port.json's `lp64` |
| `android-host-only`, `runtime-internal`, `platform-flags`, `vulkan`, `variadic-prototypes` | Android | the Android builds' special cases |
| `validator`, `validator-main` | Linux | the units the map validator links |
| `console-keep-asserts`, `console-debug-tools`, `console-hot-unit` | consoles | `HALO_CONSOLE_KEEP_ASSERTS`, left out without `--console-debug-tools`, `HALO_CONSOLE_HOT_UNIT` |

## Moving a file

1. `git mv` the file.
2. Change its path in `tools/modules.txt`. Keep its set and tags: they are how it compiles.
3. If headers move too, the folders on the include paths still matter: the manifest covers compiled units, not headers.
4. `python3 tools/modules.py check` (every source listed, every listed file there) and `python3 tools/compile_flags.py check`. A moved unit shows in the flags check as one gone and one newly built with the same flags; `python3 tools/compile_flags.py update` writes the new baseline, which the pull request commits. Do the same on macOS and Windows, or take the files compile-flags.yml uploads.

A new source file needs a line too: `tools/modules.py check` names it, and the files beside it show which set and tags it takes.

`python3 tools/modules.py where <file>` prints a file's line; `python3 tools/modules.py list <set> [--tag <tag>]` lists a set.

## The compile-flags baseline

`tools/compile_flags/<rule>.txt` holds every unit's compile flags per target, as `configure.py --portable --pgo=off --lto=off` writes them (and `--ark` for `linux-ark`): each set of flags, then the units compiled with it. `python3 tools/compile_flags.py check` configures, reads every compile out of build.ninja and fails on any change: a flag added, dropped or moved, a unit no longer built or newly built. The compiler is kept by its ninja variable, and the commit, version, checkout, Homebrew, NDK and home paths are left out, so the same commit gives the same files on any runner of that system. pr.yml checks the Linux and Android targets on every pull request; compile-flags.yml checks macOS's and Windows' when the build tools change. A change meant to change flags updates the baseline in the same pull request.

## Console repositories

The console ports' `build.py` files read the game's units through `tools/console_build.py`. `ConsolePort.game_sources` and `game_units` read the manifest already, so the decomp's units follow it with no change on their side. What each repository still lists by folder or by name:

- **warthog-xbox** (`port/xbox/build.py`): `XBOX_PORT_GAME_SOURCES` (37 of the port's game units by name, under `PORT_LINUX_GAME`), and `P2P_SOURCES`, `DELTA_SOURCES`, `MENU_TEXT_SOURCES`, `CONSOLE_REPORTS_SOURCES`, `CONFIG_SOURCE`, `msvc_comdat.c`, the linker and Bink stubs and `console_link_panel.c`/`console_link.c` as `LINUX_SRC / name`, `PORT_LINUX_GAME / name` or `CONSOLE_LINK_DIR / name` (16 lines). Change each to `port.manifest().find(name)` (the path under the game's folder, wherever the file is; `game /` comes off where it was added), and `XBOX_GAME_CXX_SOURCES` to `port.manifest().units("game-cxx")`.
- **warthog-360** (`port/xbox360/build.py`): globs `config["game_sources"]` (port/linux/game), `CONSOLE_DIR / "game"` and `LINUX_DIR / "src"`, then drops `REPLACED_PLATFORM_SOURCES` by name and picks `HTTPS_PLATFORM_SOURCES` by name. Change the globs to `port.manifest().units("port-game")`, `units("console-game")` and `units("platform")`; the name sets keep working.
- **warthog-wiiu** (`port/wiiu/build.py`): the same three globs (`LINUX_GAME`, `CONSOLE_GAME`, `LINUX_SRC`) and the same two name sets. The same change.
- **warthog-switch** (`port/switch/build.py`): globs `port_game_dir` (`config["game_sources"]`), the game's `port/linux/src` and the Android guest runtime, and names `posix_files.c`, `posix_upnp.c`, `posix_browser.c` and `xiso.c` under `LINUX_DIR / "src"`. Change the globs to `port.manifest().units("port-game")`, `units("platform")` and `units("android-guest")` (its `runtime-internal` tag is guest_thread.c and guest_start.c), and the names to `port.manifest().find(name)`. It takes `VERSION_SOURCES`, `VARIADIC_PROTOTYPE_FILES` and `director_sources()` from the game's tools, which already read the manifest. Its overrides folder mirrors the game's paths (`overrides/port/linux/src/msvc_crt.c`), so an override of a moved file moves with it.

Each repository makes the change when it bumps its game submodule to a commit with the manifest, and checks it with its own build: the console's build.ninja before and after should differ only in configure's inputs.
