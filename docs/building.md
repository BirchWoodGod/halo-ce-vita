# Building

## Desktop, Android and the server

You need Python 3, [ninja](https://ninja-build.org/) and clang. The game
supplies the Xbox SDK declarations it uses, so you don't need the SDK.

```sh
python3 configure.py
ninja linux64     # or windows64, macos, freebsd64: plain `ninja` on Linux and Windows builds the 32-bit game, which is no longer released
```

| Target | Result | Instructions |
| --- | --- | --- |
| `ninja macos` | `build/macos/ChupathingyCE.app` | [port/macos/README.md](../port/macos/README.md) |
| `ninja linux64` | `build/linux64/chupathingy` (64-bit) | [port/linux/README.md](../port/linux/README.md) |
| `ninja linux` | `build/linux/chupathingy`, 32-bit: CI's test build, not released from 0.9.3a | [port/linux/README.md](../port/linux/README.md) |
| `ninja windows` | `build/windows/chupathingy.exe`, 32-bit, not released from 0.9.3a (Chupathingy32 builds it with `--window-rebase`) | [port/windows/README.md](../port/windows/README.md) |
| `ninja windows64` | `build/windows64/chupathingy.exe`, the 64-bit game | [port/windows/README.md](../port/windows/README.md#64-bit) |
| `ninja freebsd64` | `build/freebsd64/chupathingy`, on FreeBSD | [port/unix/README.md](../port/unix/README.md) |
| `ninja android64_apk` | the Android app, as released | [port/android/README.md](../port/android/README.md#build-and-install-the-app) |
| `ninja server` | `build/server-<arch>/chupathingyce-server`, the dedicated server (Linux) | [server/docs/building.md](../server/docs/building.md) |
| `ninja server-windows64` | `build/server-windows64/chupathingyce-server.exe`, the dedicated server for 64-bit Windows, on Windows | [server/docs/building.md](../server/docs/building.md) |

Useful `configure.py` options:

| Option | What it does |
| --- | --- |
| `--release` | A release build, as players get. Without it, a failed check stops the game. |
| `--portable` | A Linux or Windows build that runs on any x86-64 computer, or a universal Mac application, to give to others. The Linux builds also run on older distributions and on SteamOS: refer to "Portable build" in [port/linux/README.md](../port/linux/README.md#portable-build). |
| `--no-game-browser` | Leaves out the game list and server browser (on in every build unless you pass this; the dedicated server always has it). |
| `--without-bgfx` | The 64-bit desktop builds without the bgfx renderer (Metal on macOS, Vulkan or Direct3D elsewhere). The default renderer on those builds is bgfx, and OpenGL one setting away; without bgfx it is OpenGL. The first build fetches bgfx at pinned commits. |
| `--without-ffmpeg` | Leaves FFmpeg out, so the game skips the movies. |
| `--without-ragdolls` | The desktop builds without ragdolls and the Jolt Physics they need, for a toolchain that can't build Jolt. |
| `--lto={full,thin,off}` | Link-time optimisation. `full` is the default; `thin` links in parallel. |
| `--pgo[={use,train,off}]` | Profile-guided optimisation. `use` is the default (the profiles in `pgo/`); `train` records a new profile from a build that plays every campaign level, which needs the game data and a display. |
| `--linux-cc BINARY`, `--compiler-launcher BINARY` | The compiler for the Linux builds and the server, and a program that runs each compile (ccache). |
| `--halo2` | Halo 2 and Halo 3 modes (Project Ark's units). The 64-bit desktop releases, the Android app (android64) and a Halo 2 server are built with it. Off by default. |
| `--reach` | With `--halo2`: reads Reach's MCC maps through Halo 3 mode's reader, a work in progress (`port/linux/game/reach`). On only with `HALO_REACH=1` as well. Never in a release. |
| `--server-module DIR` | The dedicated server with a server module's units: every C file under `DIR`, with the defines in `DIR/server_module.json`. A module lives in its own repository with the game as a submodule. See [server/docs/building.md](../server/docs/building.md). |
| `--android-ndk DIR`, `--android-guest-cc BINARY`, `--android-vulkan-validation` | The Android NDK, the clang for the Switch port's guest, and the Vulkan validation layer in the app (adds about 30 MB). |
| `--console-limits`, `--window-rebase` | Desktop test builds of a console's side: [below](#desktop-test-builds-of-a-consoles-side). |

`python3 configure.py --help` lists every option.
| `--packaged` | A build for a package manager: it never updates itself, and on Linux keeps its data and settings in `~/.local/share/chupathingyce` ([docs/install.md](install.md#package-managers)). |
The console ports (original Xbox, Xbox 360, Switch, Wii U, PS3) are built from their own
repositories, with this one as a submodule: [Console ports](#console-ports), below.

The iPhone, iPad and Apple TV builds come from `port/ios` (`ninja ios` and
`ninja tvos`, with `configure.py --console-port port/ios` and an SDL3 built
for iOS), on a Mac with Xcode: see [port/ios/README.md](../port/ios/README.md). They aren't in the
nightlies or releases yet.

The version being made is in `VERSION`. Releases are built and published by
the project's release workflow; the builds on this repository's Actions page
are for checking changes. A pull request gets a quick check (the Linux
build, the tests and the 64-bit Linux server). Every platform builds in the
nightly, in test builds and in releases, and by hand on any branch. Debug
builds are made only for nightlies, test builds and releases. See
[ci.md](ci.md).

## Console ports

Each console port lives in a repository of its own, with this repository
(the game) pinned as a git submodule. The console repository holds only its
port; the game holds the shared code, its console hooks, `port/console` and
the build's generic side (`tools/console_build.py`).

| Repository | Console | Status | Maintained by |
| --- | --- | --- | --- |
| [ChupathingyCE/warthog-xbox](https://github.com/ChupathingyCE/warthog-xbox) | original Xbox | Test builds: plays online, joins games of up to 32 and hosts up to 16 (8 online), with Halo CE+ Xbox maps, and Custom Edition maps from its Map Browser; [releases](https://github.com/ChupathingyCE/warthog-xbox/releases) | Milenko |
| [ChupathingyCE/warthog-360](https://github.com/ChupathingyCE/warthog-360) | Xbox 360 | Test builds: RGH/JTAG or a softmod (BadUpdate, BadAvatar); testers play them on real consoles, multiplayer first, up to 32 players; [releases](https://github.com/ChupathingyCE/warthog-360/releases) | Milenko |
| [ChupathingyCE/warthog-switch](https://github.com/ChupathingyCE/warthog-switch) | Switch | Working: boots and plays on Switch hardware; [releases](https://github.com/ChupathingyCE/warthog-switch/releases) | [thelinkin3000](https://github.com/thelinkin3000) |
| [ChupathingyCE/warthog-wiiu](https://github.com/ChupathingyCE/warthog-wiiu) | Wii U | Plays on hardware and joins servers online; [public test builds](https://github.com/ChupathingyCE/warthog-wiiu/releases) | Milenko |
| [ChupathingyCE/warthog-ps3](https://github.com/ChupathingyCE/warthog-ps3) | PS3 | Work in progress, built with PSL1GHT; the game is Matt's own fork (`Mayo1970/chupathingyce`, branch `ps3`) | [Mayo1970](https://github.com/Mayo1970) |

A console repository looks like this:

```
warthog-xbox/
    chupathingyce/      the game, a submodule
    port/xbox/          the port: its sources and build.py
    tools/              the port's own tools (packaging, the build's stamp)
    build.ninja         written by configure.py
    build/xbox/         the build's output
```

From the console repository's root:

```sh
git submodule update --init
python3 chupathingyce/configure.py --console-port port/xbox [options]
ninja xbox
```

`configure.py` writes `build.ninja` in the folder it runs from, with paths
from there: the game's sources from `chupathingyce/`, the port's from
`port/xbox/`, and the output in `build/`. Run this way it generates the
console's targets only. `ninja` reruns `configure.py` with the same options
when the game's build files or the port's `build.py` change, and after a
submodule update.

A port can also be built from a checkout of the game itself: `python3
configure.py --console-port ../warthog-xbox/port/xbox` in the game's root
adds the console's targets to the desktop ones.

### A port's build.py

`--console-port DIR` loads `DIR/build.py`, which has:

| Function | What it does |
| --- | --- |
| `add_arguments(parser)` | optional: the port's own `configure.py` options (`--xbox-d3d8`, `--oxdk`) |
| `configure_inputs(port)` | the port's files and folders whose change reruns `configure.py` |
| `generate(n, sln, port)` | writes the port's rules and targets; generates nothing when its toolchain is missing |

`port` is a `ConsolePort` (`tools/console_build.py`): `port.game` and
`port.root` are the game's and the port's folders as `build.ninja` names
them, and it lists the game's sources (the module manifest,
`tools/modules.txt`: `port.manifest()` finds any of the game's units by
set, tag or name, wherever it is; [modules.md](modules.md)), defines and
include folders (`port/linux/port.json`) under the game's folder. `sln` holds
`configure.py`'s settings: `sln.build_dir`, `sln.port_release`, the console
options below, and every option by name in `sln.args`. While
`configure.py` runs, `build.py` can import the game's build modules
(`tools.console_build`, `tools.ninja_syntax`, `tools.version`).

### Options for every console

| Option | What it does |
| --- | --- |
| `--console-port DIR` | a console port's folder; may be given more than once |
| `--release` | assertions are not checked; a failed one is logged and the game goes on |
| `--console-players {16,24,32,64}` | the players the network tables hold (`HALO_CONSOLE_PLAYERS`). 16 is the original Xbox's; more are test builds |
| `--console-debug-tools` | keeps the debug decomp's developer tools (`HALO_CONSOLE_DEBUG_TOOLS`), which console builds leave out by default |
| `--console-checkpoint-trace` | a test build: the log says which safety check (`game_safe_to_save`) holds up each checkpoint, and traces the script `mission_shoot` (`HALO_CONSOLE_CHECKPOINT_TRACE`). Off by default |
| `--console-no-debug-asserts` | the release-style build: the debug decomp's asserts compiled out as retail compiled them out, but for the memory checks of `source/memory` and `source/cseries` (`HALO_CONSOLE_NO_DEBUG_ASSERTS`) |

A port adds its own options (toolchains and SDK libraries) with
`add_arguments`; its README has them.

### What goes where

The shared code tests console capabilities, never a console's name, where
another console could use the same hook: `HALO_CONSOLE_*` defines and
`console.*` settings. A port turns a capability on from its own build's
define in `port/linux/include/halo_console_features.h`, which lists them
and what each hook asks of the port, or on its compile lines:

| Capability | What it is |
| --- | --- |
| `HALO_CONSOLE_PLAYERS` | the players the network tables hold, and the console's session limits (`halo_port_limits.h`) |
| `HALO_CONSOLE_MEMORY_CLASS` | the port answers for its memory class: the baseline's sizes, or larger caches and buffers above it (`halo_console_memory.h`) |
| `HALO_CONSOLE_DELTA` | Delta Peer as a client |
| `HALO_CONSOLE_HOST_PLAYERS` | the most players a game the console hosts takes, held in the game itself (the original Xbox: 16, though its builds of 32 join 32) |
| `HALO_CONSOLE_NO_*` | the desktop extras a console leaves out (`halo_port_features.h`, a port's prefix header) |
| `HALO_CONSOLE_ONLINE_GAMES` | the console's own Online Games screen |
| `HALO_CONSOLE_MENU_PLATFORM` | the console's name for the menus (`x360`, `wiiu`): the Chupathingy menus' rows marked `console` or with that name in place of the desktop's, packed with no gaps, and ui.map's button pictures in the prompts (`port/assets/menus/README.md`, `tools/port_settings.py`) |
| `HALO_CONSOLE_PROFILE_ID` | on the port's compile line: Delta Peer's PROFILE carries `console_profile_id()`, the port's (a console linked with Link Profile, `port/console/link`) |
| `HALO_CONSOLE_HTTPS` | HTTPS over the console's own sockets, with pinned keys and roots (`port/console/https`, [console-https.md](console-https.md)) |
| `HALO_CONSOLE_LOG_BUFFER`, `HALO_CONSOLE_LOG_THROTTLE` | a log whose writes are slow |
| `HALO_CONSOLE_GPU_RESOURCE_HOOKS`, `HALO_CONSOLE_NO_WRITE_WATCH`, `HALO_CONSOLE_HOST_ART`, `HALO_CONSOLE_MAP_LOAD_HOOKS`, `HALO_CONSOLE_STATUS_LINE` | a console renderer of its own |
| `HALO_CONSOLE_GL_LAYER` | a console whose OpenGL is the port's own layer over another graphics API |
| `HALO_CONSOLE_GLES2` | a console with OpenGL ES 2 only (the Steam Link): the renderer's ES path, filled out by the port's `console_gles2_layer` |
| `HALO_CONSOLE_SETUP_SCREENS`, `HALO_CONSOLE_CACHE_SCREEN`, `HALO_CONSOLE_PERFORMANCE_MODE` | a console on a television with no dialogs: the port's own start-up screens, a progress screen while the cache files are made, and a lighter picture for a slow console |
| `HALO_CONSOLE_GAME_REPORTS` | the reports of the games the console joins, sent to the site (`port/console/reports`) |
| `HALO_CONSOLE_CE_SHARED_TAG_CACHE`, `HALO_CONSOLE_CE_BITMAPS` | Custom Edition maps on a console: the console's own tag cache lent to the map, and its bitmaps made the console's as they are read (`halo_port_features.h`) |
| `HALO_CONSOLE_XBOX_RENDER_SIZES` | the Xbox's texture cache and frame draw limits on a build that otherwise has the desktop's |
| `HALO_CONSOLE_DEBUG_CHANNEL`, `HALO_CONSOLE_HALT_TO_LAUNCHER` | a console without a standard error, whose halts go back to its launcher |
| `HALO_CONSOLE_BRINGUP_LOG` | with the developer tools, a console's bring-up logs (frame stages, the main loop's pulse, init.txt's `later` commands) |
| `HALO_BIG_ENDIAN` | a big-endian console: the maps' headers and tags byte-swapped as they load (`port/console/game`, `tools/tag_swap_generate.py`) |
| `HALO_WINDOW_TRANSLATED` | with `HALO_64BIT`, a 32-bit console's Xbox addresses in a window placed wherever it has room (`source/cseries/xbox_address.h`) |
| `HALO_CONSOLE_WINDOW_LOW` | with `HALO_WINDOW_TRANSLATED`, where a console with less memory starts that window (set in the port's own build; 0x7D000000 gives a 48 MB game heap), its heap's room logged at start and a full heap stopping the game with a message |
| `HALO_CONSOLE_FILL_SAVERS` | lights and shadows drawn only in the screen rectangle they can reach. On by default where a port turns it on (Wii U, Xbox 360); on a build with an environment, `HALO_LIGHT_SCISSOR=0` and `HALO_SHADOW_SCISSOR=0` draw them unclipped again, to rule them out when a light or shadow ends in a straight edge |
| `HALO_CONSOLE_COLLISION_CACHES` | the collision tests' caches, with the same answers (`halo_console_features.h`). On a build with an environment, `HALO_POINT_LEAF_CACHE=0` turns off the particles' and contrails' leaf cache, and `HALO_POINT_LEAF_CACHE_VERIFY=1` walks as well and logs any difference |

### Link Profile on a console

`port/console/link` is a console's Link Profile (docs/delta/link.md, "Delta
Link"): `console_link.c` (the device key, the code, the requests, plain C)
and `console_link_panel.c` (the DELTA PROFILE panel over Online Games, game
code). A port builds both, with `port/third_party/qrcodegen` and the
internet play's `p2p_crypto.c`, fills a `struct console_link_port` (a
plain HTTP request to the console list's host, and later an HTTPS one; a
thread; a lock; random bytes; the clock; the log; where the key and the
link are kept), calls `console_link_initialize` at the start, opens the
panel with Start on its Online Games, and defines `console_profile_id`
with `-DHALO_CONSOLE_PROFILE_ID`. The pure parts also build on the host.

A console's name stays in the shared code only for what is that console's
alone: `HALO_XBOX_CONSOLE` is the original Xbox's own target (the game as
the Xbox ran it, its SDK's calls, the game's calls into `port/xbox`), and
`HALO_SWITCH_CONSOLE` the Switch's settings and renderer calls.

A console's own code, its build script and its packaging stay in its
repository. A change to the shared code goes to the game first; the
console repository then moves its submodule to it.

### Desktop test builds of a console's side

| Option | What it does |
| --- | --- |
| `--console-limits` | a desktop build with the original Xbox's network and object limits, to test the console's side of cross-play on one computer; never a build to ship |
| `--window-rebase` | the 32-bit Linux build with its Xbox memory window wherever `HALO_WINDOW_BASE` puts it, as the Switch's guest has it, never a build to ship; the 32-bit Windows build with its window wherever it fits, as Chupathingy32 ships it (32-bit Windows keeps `0x80000000` for itself) |
