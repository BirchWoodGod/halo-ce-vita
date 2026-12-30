# Modules: the source manifest

`tools/modules.txt` lists every source file the builds compile, one line each:

    path                                    module        set        tags
    port/linux/src/posix_update.c           services      platform   host-abi tls
    port/common/modes/forge/game/forge.c    modes/forge   port-game
    source/memory/data.c                    decomp        game       console-keep-asserts

Every build tool takes its units from it (`tools/modules.py`): the desktop builds (`tools/linux_build.py`, `lp64_build.py` for linux64, macOS and the 64-bit servers, `unix64_build.py` for FreeBSD, `windows_build.py`, `android64_build.py`, `server_build.py`), the console ports through `tools/console_build.py`, and the safety net's flags stage, which names each changed unit's module. Before the manifest, the folder a file sat in decided how it compiled (`port/linux/game` the game's ABI, `port/linux/src` the platform layer's, a `posix_` name the host's own). Now the set and tags do, so where a file sits decides nothing.

## The columns

- **module**: the piece of the game the file belongs to, from the modular map: `decomp` (the decompiled game, not split yet), `platform/core`, `render`, `ui`, `content`, `online-core`, `delta`, `mcc`, `modes/forge`, `modes/stubbs`, `server`, and so on. No build reads it yet. It says where the file is going.
- **set**: which units a build compiles it as. Each set compiles the way its folder did before the manifest.

| Set | Was | Compiled as |
|---|---|---|
| `game` | `source/**/*.c` | the decomp's sources |
| `unbuilt` | port.json's `exclude`, and the decomp's C++ and assembly | not compiled (zlib's and libtiff's own programs) |
| `game-cxx` | named in warthog-xbox | the Xbox build's one C++ unit |
| `port-game` | `port/linux/game/*.c` | the port's units that see the game as its sources do |
| `jolt` | `physics_jolt.cpp` | the ragdolls' C face on Rukus (`port/third_party/rukus`), with Jolt's flags |
| `platform` | `port/linux/src/*.c` | the platform layer (tags say which take the host's ABI) |
| `steam-content` | `port/linux/src/steam_content/*.c` | the Steam content client |
| `va-loader` | `port/linux/src/va_loader` | FFmpeg's VA-API loader (an input of FFmpeg's build) |
| `director` | `port/linux/host/*.c` but the server's own | the dedicated server's director, in every build with the game list |
| `server-host`, `server-platform` | the rest of `port/linux/host`, `server/platform` | the dedicated server only |
| `windows`, `windows-pgo` | `port/windows/src`, `port/windows/pgo` | the Windows builds' own |
| `android-host`, `android-guest`, `android64`, `android-glslang` | `port/android/...` | the Android app's own; `android-guest` is the Switch port's ILP32 guest runtime |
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
| `not-console` | consoles | left out of every console build (`ConsolePort.console_units`): the Delta services layer, `port/linux/src/delta_services`, which the consoles never took |
| `no-lp64` | 64-bit builds | left out (libtiff); the same as port.json's `lp64` |
| `android-host-only`, `runtime-internal`, `platform-flags`, `vulkan`, `variadic-prototypes` | Android | the Android builds' special cases |
| `validator`, `validator-main` | Linux | the units the map validator links |
| `console-keep-asserts`, `console-debug-tools`, `console-hot-unit` | consoles | `HALO_CONSOLE_KEEP_ASSERTS`, left out without `--console-debug-tools`, `HALO_CONSOLE_HOT_UNIT` |

## Moving a file

Files move into their module's folder, `port/common/<module>/`: `game/` for the `port-game` units, `host/` for the platform layer's (`platform`), and later `include/` for the headers. Content, input, MCC, the menus, the server's hosting code and the native tag layer are there already (`port/common/content`, `port/common/input`, `port/common/mcc`, `port/common/ui`, `port/common/server`, `port/common/native`), and so are the Forge, multiplayer bots, OpenSauce, ragdolls, Shadowrun, SPV3 and Stubbs modes (`port/common/modes/forge`, `mpbots`, `opensauce`, `ragdolls`, `shadowrun`, `spv3`, `stubbs`); a mode's folder is `port/common/modes/<mode>/`. Until the headers move, a moved unit names its own header by a path from its new folder (`../../../linux/game/mods.h`), so it reads the same file as before.

1. `git mv` the file.
2. Change its path in `tools/modules.txt`. Keep its set and tags: they are how it compiles.
3. If headers move too, the folders on the include paths still matter: the manifest covers compiled units, not headers.
4. `python3 tools/modules.py check` (every source listed, every listed file there) and `python3 tools/compile_flags.py check`. A moved unit shows in the flags check as one gone and one newly built with the same flags; `python3 tools/compile_flags.py update` writes the new baseline, which the pull request commits. Do the same on macOS and Windows, or take the files compile-flags.yml uploads.

A new source file needs a line too: `tools/modules.py check` names it, and the files beside it show which set and tags it takes.

`python3 tools/modules.py where <file>` prints a file's line; `python3 tools/modules.py list <set> [--tag <tag>]` lists a set.

## The compile-flags baseline

`tools/compile_flags/<rule>.txt` holds every unit's compile flags per target, as `configure.py --portable --pgo=off --lto=off` writes them: each set of flags, then the units compiled with it. `python3 tools/compile_flags.py check` configures, reads every compile out of build.ninja and fails on any change: a flag added, dropped or moved, a unit no longer built or newly built. The compiler is kept by its ninja variable, and the commit, version, checkout, Homebrew, NDK and home paths are left out, so the same commit gives the same files on any runner of that system. pr.yml checks the Linux and Android targets on every pull request; compile-flags.yml checks macOS's and Windows' when the build tools change. A change meant to change flags updates the baseline in the same pull request.

## Console repositories

The console ports' `build.py` files take the game's units from the manifest through `tools/console_build.py`, never from a folder:

- `port.game_units(sln, config)`: the decomp's units (the `game` set), with the console tags' flags.
- `port.console_units(set, ...)`: a set's units less the `not-console` ones, e.g. `console_units("port-game")`, `console_units("platform")`, `console_units("console-game")`, `console_units("android-guest")`.
- `port.manifest().find(name)`: one unit by its file name, wherever it is (`console_link.c`, `posix_files.c`); `has(source, tag)` for a tag (`host-abi`, `runtime-internal`).

| Repository | What it takes from the manifest |
|---|---|
| warthog-xbox | the game's units, `game-cxx`, and its named lists (`XBOX_PORT_GAME_SOURCES`, `P2P_SOURCES`, `DELTA_SOURCES`, the reports, the settings, the linker and Bink stubs, Link Profile) by `find` |
| warthog-360 | `port-game`, `console-game`, `platform` (less its `REPLACED_PLATFORM_SOURCES` by name), and `console_link.c`, `console_link_panel.c`, `windows_crt.c` by `find` |
| warthog-wiiu | the same three sets, `host-abi` for the units built with the host's ABI, and Link Profile by `find` |
| warthog-switch | `port-game`, `platform` and `android-guest` (its tags), and `posix_files.c`, `posix_upnp.c`, `posix_browser.c`, `xiso.c` by `find`. Its overrides mirror the game's paths (`overrides/port/linux/src/msvc_crt.c`), so an override of a moved file moves with it |
| warthog-ps3 | builds from its own fork of the game with its own Makefile; not on the manifest |
| chupathingy32, chupathingy-server | the game's own builds (`ninja linux`, `windows`, `server-*`, and the Steam Link port through `Linux32Units`), which read the manifest already |

So a move is the `git mv` and the manifest line, in the game alone. The manifest is one of a console repository's configure inputs, so a moved line re-runs its configure. A console repository checks a game bump the same way: its build.ninja before and after should differ only in configure's inputs, and in the units the bump really added or removed.

Folder names that are still left, none of which decides what compiles: the include paths (`-I`/`-iquote` of `port/linux/src`, `port/linux/game`, `port/console/link`), the header lists given as implicit inputs, warthog-360's and warthog-xbox's SDK case-link step (`tools/xdk*_case_links.py ... chupathingyce/port/linux/game`), and the host tests' scripts (`port/*/tests/run.sh`), which compile a few named files. A move that takes headers with it changes the include paths too (step 3 above).
