# Vita

`ninja vita` builds the game for the PlayStation Vita as a homebrew VPK
(`build/vita/warthog.vpk`). The game is the `chupathingyce/` submodule;
this folder holds the Vita's own code and `build.py`, which the game's
`configure.py` loads (`--console-port port/vita`).

## Two compilers

- **clang** compiles the game, the desktop platform layer it shares
  (the game's `port/linux/src`, less what `REPLACED_PLATFORM_SOURCES` lists)
  and the port's units in the platform layer's terms (`platform/`) for the
  Cortex-A9 with the game's MSVC ABI: 32-bit enums, 16-bit `wchar_t`, signed
  `char`, and `-fmax-type-align=1` (the game reads floats through pointers of
  no particular alignment, which the A9's VLDR faults on).
- **VitaSDK's GCC** compiles the Vita side (`host/`) with the SDK's ABI,
  because the Sce headers' structures depend on it, and links the whole
  against newlib, SDL3 (sound only) and the system's stub libraries. The two
  halves meet only through `include/vita_host.h`, whose parameters are 32-bit
  scalars and pointers.

The clang side is optimized as one module (link-time optimization, the
game's `--lto`, on by default: `ld.lld -r` makes one object of it for GCC's
link; `--lto off` builds without). A `--release` build also compiles the
debug decomp's asserts out (the game's `--console-no-debug-asserts`; a dev
build keeps them). Measured on b30 (dev builds, 120 s of the beach): 8.8
frames a second as before, 10.1 with LTO, 10.5 without the asserts, 12.4
with both and the view-only interpolation below, 12.8 with the original
structure walk too. Two options stay off:
`--vita-aligned hot` (the hot directories without `-fmax-type-align=1`)
faulted in the b30 fight (an unaligned load in the rasterizer's environment
draw), and `--pgo-profile` with the game's Linux profile gave nothing
measurable (9.0).

The Vita sets two of the game's console capabilities for its speed:
`HALO_CONSOLE_VIEW_INTERPOLATION` (frames between ticks move the view only:
no snapshot of every object after each tick, 9-10 ms of a b30 frame) and
`HALO_CONSOLE_NO_STRUCTURE_CULLING` (the level's surfaces walked as the
original game walks them: the culling's tests cost the A9 more than they
spare the GPU).

Round 2 (on the game's main of Nov 21: 11.6 frames a second on b30, worst
8.4) adds the console gates upstream merged from Halo CE Vita's work
(`HALO_CONSOLE_FEWER_WALKS`, `_MARKER_LOOKUPS`, `_ANIMATION_FRAMES`,
`_XBOX_MAP_SIZES`), still props' node matrices left as they are
(`HALO_CONSOLE_STATIC_SCENERY`: 11.9), four open pull requests from the same
work and the Xbox's particle limit (12.4), and Halo CE Vita's defaults:
dynamic resolution and 8-pixel object culling (13.1, worst 8.6; up to 30
before the beach fight). All of the simulation's changes give the same
results; the defaults change only what is drawn. `overrides/README.md` says
which files wait on which pull request.

## What is the Vita's own

| Folder | What |
| --- | --- |
| `host/vita_main.c` | the process, the data folder, `env.txt`, the log thread, the game's thread (16 MB stack), the watchdog |
| `host/vita_memory.c` | the Xbox window (one 128 MB block, made before the platform layer's constructors) and `mmap` over it |
| `host/vita_gxm.c`, `platform/d3d8_gxm.c`, `vita_textures.c`, `nv2a_*_cg.c` | the Direct3D device on GXM (in d3d8_gl.c's place), its Cg translators, texture cache and shader cache; `app0/shaders.pak` the shipped programs |
| `host/vita_input.c`, `vita_controls.c`, `vita_ctrl_ports.c`, `platform/vita_pad.c`, `vita_xinput.c` | buttons, sticks, touch zones, the rear pad's guard, gyro aiming, as XInput |
| `host/vita_net.c` | sockets over SceNet |
| `host/vita_ime.c`, `platform/vita_platform.c` | the system's keyboard (the IME dialog) for the game's text: the on-screen keyboard's (a profile's name, a map search), the menus' text fields (a game's name, a password), the Guide's search; the game's `HALO_CONSOLE_SYSTEM_KEYBOARD` asks for it (`console_system_keyboard_*`), and the game list's passwords take what it typed as keys |
| `host/vita_clocks.c`, `vita_fourth_core.c`, `vita_cpu.c` | clocks, the fourth core, core load |
| `platform/vita_platform.c` | the window and events the game asks of `sdl_platform.c` |
| `setup/`, `host/vita_setup.c` | the first start's screens before the game (the game's `HALO_CONSOLE_SETUP_SCREENS` hooks): the maps found on the card, a disc image's maps copied in (another game's `maps` folder there is kept as `maps-old`), the updater's screens; drawn by the processor into the display's own buffers, `tests/setup_test.c` and `tools/vita_setup_test.py` run them on Linux |
| `platform/vita_glue.c` | what the renderer asked of Halo CE Vita's game, answered for Chupathingy's |
| `overrides/` | game files the Vita needs fixed, until upstream has them (README there) |

## Movies

The intro, attract and credits movies are Bink files, which nothing here
decodes: the Vita plays H.264 MP4 copies the player makes of their own
(`<data>/movies/<name>.mp4`, or Halo CE Vita's `ux0:data/haloce-vita/movies/`
read where it is) with the system's own video player, SceAvPlayer
(`host/vita_movie.c`, from Halo CE Vita). `platform/bink_vita.c` takes the
place of the game's `bink_null.c`: it answers the movie entry points
`bink_playback.c` calls, and the game is otherwise unchanged.

- The game looks for `d:\bink\<name>.bik` before it opens a movie, so the
  start makes a 12-byte stand-in `<data>/bink/<name>.bik` for each MP4 and
  removes the stand-ins whose MP4 is gone (`vita_movie_stand_ins`). No MP4,
  no stand-in: the game skips the movie as on any build without a decoder.
- The decoder's NV12 frames are converted to X8R8G8B8 into a ring of four
  frames of the renderer's own (uncached user RAM mapped for the GPU), and
  drawn at the present over the frame's picture, at the display's
  resolution, with the built-in blit programs; the game's quad over its own
  movie texture is left out (`halo_d3d_movie_game_texture`). The picture is
  fitted to the picture's place at the shape the file gives: a 4:3 movie
  fills the height, a 16:9 one the width; the rows the decoder adds to fill
  its last macroblock (640x360 decodes to 640x368) are cut.
- The sound plays on a BGM audio port from a thread of its own (the game's
  mixer has the main port).
- Memory, only while a movie plays: the game's own movie pool (4 MB, 16 MB
  for the intro, taken from its texture cache as on every platform), the
  ring (4.7 MB for a 640x480 movie; fewer frames, then video memory, when
  there is not that much), the player's own allocations from the C heap
  (else whole blocks of its own) and the decoder's frames in contiguous
  main memory, in whole megabytes (else video memory). `halo.log`'s `movie:
  memory` line at each movie's close says what was taken and that it was
  given back. When any of it is not there the movie is skipped (the
  player does not start, or gives no picture within 4 s), never a halt;
  without the ring alone, the game's own texture and quad draw it
  (`movie: path legacy`).
- The intro and the credits keep the Vita awake while they play, as a
  cutscene does; the attract videos, which an idle menu starts by itself,
  do not.
- `env.txt`: `HALO_NO_MOVIES=1` skips every movie; `HALO_MOVIE_ASPECT=16:9`
  (or a number, or `pixels`) forces a shape; `HALO_MOVIE_PATH=cdram` puts
  the ring in video memory, `legacy` draws the game's texture and quad
  (its GPU program must be in `shaders.pak` or compiled on the device);
  `HALO_MOVIE_AUDIO=0` no sound; `HALO_MOVIE_DUMP=n` writes the n-th frame
  as decoded (`movie_nv12.raw`) and as converted (`movie_rgb.raw`).
- `tests/run_vita_movie_aspect_test.sh` (needs ffmpeg with libx264) checks
  the shape, picture size and row pitch found in MP4s it makes.

## Debug switches (`env.txt`)

`HALO_MAPS_ROOT` (a maps folder elsewhere: no first start's screens),
`HALO_SETUP_ONLY_OWN=1`, `HALO_SETUP_FREE_MB`, `HALO_SETUP_UPDATE_TEST=1`,
`HALO_SETUP_PAD`, `HALO_SETUP_SHOTS=1` (the first start's tests:
`host/vita_setup.c` says what each does), `HALO_IME_TEXT=word` (what an
empty field's keyboard opens with, for Vita3K, whose keyboard box a script
can't type in), `HALO_HEARTBEAT_S` (a line every
n seconds: frames presented, free memory, the game's heap), `HALO_EVENTS`
(those lines written at once to `events.txt`), `HALO_UDP_LOG=a.b.c.d:port`
(the same as datagrams to a listener, with the file calls, for a run whose
card writes stop), `HALO_THREAD_SAMPLE` (every thread's state twice a second
to the UDP log), `HALO_LOCK_TRACE=n` (the first n texture locks),
`HALO_HANG_CRASH`, `HALO_CRASH_AT`, `HALO_CRASH_AT_FRAME` (a deliberate crash
for a dump), `HALO_NO_GAME`, `HALO_NO_NET`, and the game's own
(`HALO_SCREENSHOT_DIR`, `HALO_SCREENSHOT_EVERY`, `HALO_NULL_RENDERER`,
`HALO_FRAME_TIMES`). `init.txt` in the data folder runs console commands at
the start (`map_name levels\test\bloodgulch\bloodgulch`).

A test build made with `--vita-frame-split` (configure.py) times the game
thread's frame from outside the game: `HALO_FRAME_TIMING=n` writes, every n
frames, the main loop's steps (tick, sound, render, present), the tick's
updates per tick, the render's passes, every thread's run time a frame, and
with `--vita-frame-split device` (the default) the Vita's Direct3D device's
part of each step (its timing slows the device: compare frame rates with
`steps`). `platform/vita_frame_split.c` says how.

## Memory

The layout is the Xbox 360's, translated (`HALO_64BIT` with
`HALO_WINDOW_TRANSLATED`): one 176 MB block for the Xbox window, the game's
48 MB heap (`HALO_CONSOLE_WINDOW_LOW`, the game's
`halo_console_features.h`) and the 128 MB of contiguous memory, wherever the
kernel puts it; newlib's heap is 40 MB. The rebased layout (`HALO_WINDOW_REBASE`)
cannot work on the Vita: it moves values in 0x80000000-0x88000000, which is
the Vita's own memory (the program at 0x81000000, the C heap above it).
Measured at the main menu: the game's heap 39 MB, the C heap 11 MB, 27 MB of
user memory free; on b30, 44 MB of the heap and 21 MB free.

The program holds off the system's auto-suspend (`sceKernelPowerTick`, once
a second on a thread of its own) only while it must: while there is input,
while a cutscene plays, while a level loads and while a copy or a send runs.
Idle in a menu it does not, and the Vita dims and suspends by its own standby
setting (`HALO_KEEP_AWAKE=1`: never, for unattended test runs). Without any
tick the system suspended the application on the dev Vita 14 s after it
started.

## Known problems

- Halo CE is not at a steady 30 frames a second everywhere on a PS Vita:
  measured on the device, the menu runs at 48, Blood Gulch at 37, b30 at 32
  with 24 as the landing begins, c10 between 25 and 36.
- Each checkpoint stops the picture for about 1.3 s: the game state the
  Vita builds with is the desktop's 20 MB, and the game writes all of it to
  the memory card at once (the Xbox wrote 3.3 MB).
- Not yet: Custom Edition maps. The movies (below) have played in the
  emulator only, from test clips. Online Games, Link Profile and the
  Delta Guide are in the build but little tested online.
- Text chat: typed lines use the system keyboard and the D-pad says the
  quick lines, but the chat settings page is not shown yet, and chat has
  not been run on a PS Vita.
- Programs come from `app0/shaders.pak`. One it lacks needs the system's own
  compiler, `libshacccg.suprx`; without it what uses the program isn't drawn.
  Known: `d2829152e73577a1`, a fill of one colour drawn as b30, c10 and c40
  start (levels with water), to be added when the pack is next made.
- Select Map's search opens with Triangle; the screen doesn't say so.
- "failed to change bitmap hardware format" lines in debug.txt at start.
