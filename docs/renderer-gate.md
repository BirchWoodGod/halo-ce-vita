# The renderer gate

`tools/renderer_gate.py` answers one question for the machine it runs on:
does bgfx draw the same picture as OpenGL, and does it draw it faster? bgfx
becomes a platform's default renderer only where both answers are yes.
OpenGL stays one setting away (`display.renderer = "gl"`) either way.

It prints `PASS` or `FAIL` with the reasons, and writes `report.md`,
`report.html` (the pictures side by side, the differences first) and
`results.json` to `--out`.

## Running it

macOS (Metal):

```
HALO_DATA_ROOT_SCRIPT=<script that makes a data root of links to the maps> \
python3 tools/renderer_gate.py --binary build/macos/chupathingy \
    --maps <stock Xbox maps> --maps-ce path/to/ce/maps --maps-mcc path/to/workshop/content/976730 \
    --bench --bench-map bloodgulch --bench-map damnation \
    --out gate
```

Linux (Vulkan), with each copy on its own Xvfb display:

```
python3 tools/renderer_gate.py --binary build/linux64/chupathingy --xvfb :93 \
    --env HALO_VULKAN_BLOCKLIST=false --out gate ...
```

`HALO_VULKAN_BLOCKLIST=false` lets bgfx run on Mesa's software Vulkan
(lavapipe), which the blocklist would otherwise skip for OpenGL. Pictures
from a software renderer are fine for the looks half; its frame times say
nothing about a real GPU.

Windows: `--second d3d11` checks Direct3D 11 instead of Vulkan, and
`--second d3d12` Direct3D 12; run it once for each. `HALO_DATA_ROOT_SCRIPT` is run with `bash`, so use Git Bash's, or a
script of your own that makes the same links.

It needs Python 3 with numpy and Pillow, and a build from after the
`screenshot` console command and `debug.freeze_at_tick` were added. Maps come
from a data root of links made by the script `HALO_DATA_ROOT_SCRIPT` names
(as for `tools/picture_check.py`); nothing is copied.

## Pictures

For each map in `tools/renderer_gate_views.txt` the build starts once per
renderer in a solo game that stops at a fixed tick
(`debug.freeze_at_tick`, 300 by default, ten seconds in; campaign levels
stop later). A stopped game draws the same moment over and over, so both
renderers get the very same scene: the same particles, the same sky, the
same Marines. Frames between ticks are off (`display.interpolation`),
since a stopped game has no next tick to blend towards.

A view is one of:

- `player`: the player's own view, with the HUD and the weapon;
- `spawn <turn> [pitch]`: the debug camera at the player's eyes, turned;
- `camera x y z yaw pitch`: the debug camera at a fixed spot.

A solo multiplayer game puts the player at a random spawn, so `player` and
`spawn` views are for campaign levels, whose start is fixed. Multiplayer maps
get fixed cameras, and `action:<map>` views: the map in the recorded game of
`tools/test_determinism.py` (the scripted bot playing), recorded once and
played back on each renderer, stopped at its tick. That's where the HUD, the
weapon, shots and effects are checked. The recorded game is hosted on
127.0.0.1's game port, so the gate waits while another copy of the game on
the machine holds it.

The game saves each picture itself with the console's `screenshot <name>`
command (the same read-back as the screenshot key, the window as shown), so
nothing captures the screen and the tool works the same on every system. A
view is taken again until two pictures in a row are the same, which waits
out textures still streaming in and bgfx's shaders still compiling.

Each pair is compared four ways:

| Measure | What it catches | Limit (option) |
| --- | --- | --- |
| SSIM of the brightness, after a 2x2 average | missing or different detail, holes, a broken shader | `--min-ssim 0.97` |
| Share of pixels whose color moved by more than 24, after a 2x2 average | anything local: a missing light, a decal, an effect | `--max-changed 0.01` |
| Changed share of the worst part of a 16x9 grid | something small drawn differently: a HUD meter, the weapon, a tree | `--max-tile 0.08` |
| Change in average brightness | a picture that is darker or brighter overall (gamma, fog, lighting) | `--max-brightness 1.5` |

The 2x2 average keeps anti-aliasing at edges from counting on its own. A
view that is inside all four limits matches. The report shows OpenGL, the
other renderer and a picture of the difference (OpenGL faded, the changed
pixels red) for each view.

`--repeat-first` runs each renderer twice. Where either differs from itself
(a campaign level whose AI or weather doesn't stop with the game, a
flickering light), or a view never held still, a view that differs is
`UNSTEADY`: it is shown with its numbers and isn't counted.

When the renderer's log says it has no pass for a setting ("anti-aliasing:
fxaa is not in the bgfx renderer yet, so msaa2x") or skips a kind of draw
("bgfx: wireframe (not drawn yet)"), the view is `NOT IN BGFX` whatever the
pictures say: an anti-aliasing pass changes little that the 2x2 average
keeps.

`--from-pictures` runs nothing: it compares the pictures already in `--out`
again (with other limits, say) and keeps the frame times of an earlier
`--bench`.

`--variant name:NAME=VALUE[,NAME=VALUE]` takes the pictures again with
settings changed on both renderers, such as
`--variant fxaa:HALO_ANTI_ALIASING=fxaa` or
`--variant ppl:HALO_PER_PIXEL_LIGHTING=true`. This is how the parity table
is checked. Only the default settings decide the verdict.

## Frame time

`--bench` runs `tools/bench.py` on each `--bench-map` (Xbox multiplayer
maps; Blood Gulch by default) for both renderers: a recorded game played
back in a window at `--size`, V-Sync off, no frame cap, `--bench-runs`
times, the median kept. bgfx passes on a map when:

- its mean frame time is at least `--bench-margin` (5%) lower than OpenGL's,
- its p99 frame time is no higher,
- its 1% low frame rate is no lower,
- and it did not fall back to OpenGL.

Nothing else should be running on the machine while it measures. The gate
notes the load average before and after each map, and a map measured with
a load of 1.0 or more, before or after, fails as "busy", to be measured
again.

## Draw hashes

A change to one renderer's internals (the order it draws in, a scissor, a
state it skips) should leave every picture as it was. `tools/draw_hash.py`
shows that without comparing screenshots by eye (#1553):

    python3 tools/draw_hash.py run build/linux64/chupathingy --out dh --xvfb :96 \
        --a HALO_MY_SWITCH=0 --b HALO_MY_SWITCH=1 --map b30 --map d40 --repeat

With `debug.draw_hash` on, the game logs a line each frame with three
hashes of what the Direct3D layer was handed (`port/linux/src/d3d8_draw_hash.inl`):

- `stream`: every draw and clear in order: its targets, vertex program, the
  constants the program reads, the render and texture stage states, each
  texture's pixels, the indices and the vertex bytes the program reads;
- `set`: the same draws in any order;
- `picture`: the frame's colours as drawn, before the window's scaling and
  without alpha, which the game uses as scratch (OpenGL only).

Addresses in the game's memory are left out and contents hashed instead, so
they don't change from run to run. `debug.fixed_step` makes the run itself
repeat: every frame is one tick, however long it took to draw. Without it,
how many frames fell between two ticks depends on the machine's speed, and
what the renderer eases from frame to frame (a moving object's lighting)
ends a few bits apart. With it, each game also starts from the same
random numbers (the game's seed, `debug.determinism_seed`, and the effects'
local seed). Nothing it draws waits on the clock either: every read of the
map finishes before the game goes on (`cache_file_read`), and the high-res
text makes each glyph's distance field as the glyph is first drawn
(`text_hires.c`), not on its worker thread or within a frame's time budget.
Otherwise a texture is drawn from whichever frame its read happened to
finish by, and a glyph lands in the atlas wherever the worker put it, so on
a busy machine two runs of one build drew a tick or two differently (a10's
first ticks: tools/safety_net.py failed builds that changed nothing). Two
runs of one build give the same three hashes frame for frame, however busy
the machine. `--repeat` runs A once more and
leaves out every tick the two runs of A differ on: such a tick proves
nothing either way, and is worth a trace (`debug.draw_hash_trace`), since
none is expected.

Each map (a campaign level's start, or an empty multiplayer game: the
recorded action games are network games, which don't run under the fixed
step) is played to `--tick` with settings A and with settings B, and each
tick's frame is called `same`, `same draws` (the same draws in another
order and the same picture), `same picture` (other draws, the same
picture) or `different`. What to expect:

- A change below the Direct3D layer that only skips pixels, like a scissor
  the game asks the renderer for, gives `same`: the draws don't change, and
  the picture shows whether the pixels did.
- A change that moves draws gives `same draws` at best. The draws that come
  after the moved ones inherit other leftovers; the hash counts render
  states as they decide a draw (combiner stages past the count, a constant
  no input reads, the states of a test or blend that is off, a flat
  texture's third-coordinate addressing are left out), but not every
  leftover: drawing the sky after the opaque scene (#1555) is `same picture`
  on b30, where the moved sky draws get slightly different vertex constants.
  Then the picture decides.

On bgfx a second line each frame has the `rd_` hash: the same draws as the
renderer interface (`source/rasterizer/render_device.h`) has them. Every
draw and clear the game hands over is hashed at the top of the backend's
draw, before anything decides not to draw it (a shader still compiling, the
shader prep pass, room, no target). Each is lowered from the game's own
state, not from what bgfx made of it (`port/linux/src/rd_lower.h`):
- its pipeline key and pixel variant, from the game's render and texture
  stage states, its primitive and its targets' formats;
- its programs by the game's identity (the vertex program's code, the
  combiners' words);
- the values its draw record holds, with the viewport in the game's units,
  and each stage's values (the water's bump environment, the color key);
- the device's vertex constants;
- its textures' bytes, its indices, and its vertices in one form: four
  floats a register, decoded from the game's vertex formats, the values no
  stream feeds included. A draw from the game's immediate mode and the same
  draw from its own vertices in frame memory hash the same.

Nothing of a look or of the window is in it: no translated shader, no
target pixels, no samples, no room above white. So it is the same in the
retail look and the best look, at any size, and a calling file moved onto
the interface must leave it as it was. `tools/draw_hash.py` compares it with
the others where both runs have it.

`tools/test_rd_hash.py` checks the hash itself, on a10:
- each of 22 parts of the lowering made wrong on purpose
  (`HALO_RD_HASH_FAULT`) moves the rd_ hash on every steady tick that drew,
  and leaves the draw hash as it was;
- the look and the window changed (display.hdr, 4x multisampling,
  per-pixel lighting, another size) leave the rd_ hash as it was.

The gate runs both with `--rd-hash` and counts them in its verdict. They
also run alone: `python3 tools/test_rd_hash.py --binary <build>` (it needs
`HALO_DATA_ROOT_SCRIPT`, as the gate does).

Those faults are made after the lowering, so they show the hash covers
each part, not that every input reaches the right part.
`tools/test_rd_lower.py` checks that, with no maps and no game, in the pull
requests' tests: it compiles the lowering against stub state, sets each
render state, each stage's texture stage states and each other input in
turn, and checks the fields that changed against
`tools/tests/rd_lower/expected.txt`. The inputs that land nowhere are listed
there, each with its reason. A dropped input, or one read into the wrong
field, fails it.

`debug.draw_hash_trace` logs every draw of one tick's frame with its parts'
hashes: two runs' traces show which draws differ and in which part.

A map that draws differently from run to run in one build (bloodgulch: what
streams in on its own time) is judged by its forms instead: `forms` records
every form each tick took over several base runs into a fixture
(`tools/tests/draw_hash_forms/`), and `inside` requires three runs or more
of the changed build: no tick outside the forms in every run, and no run
with more ticks outside than a base run had (docs/renderer/DESIGN.md,
Migration):

    python3 tools/draw_hash.py inside tools/tests/draw_hash_forms/bloodgulch.json run-1.log run-2.log run-3.log

## The verdict

`PASS` needs every default view to match, bgfx to have drawn every map
(no fallback), and the frame-time rules on every bench map. Without
`--bench` the best it says is `PASS (looks only)`.

## When to run it

The gate and the draw hash are for changes to the shared renderer core: the
Direct3D 8 front end, the `rd_` lowering, the bgfx backend and the code the
renderers share. A change outside that doesn't need them, and a pull request
doesn't have to show their output. Say in the pull request which you ran.

## In CI

The runs are as fixed as they can be: a fixed tick, a fixed window size,
V-Sync off, no network, muted, their own home, save and data folders. On
Linux, `--xvfb` gives every copy its own display.

No CI job runs the pictures half now: GitHub's own runners have no maps, and
the maps never go into a cache, an artifact or a download, so it runs by
hand on a machine of ours that has them (the weekly workflow for it was
removed while that self-hosted runner is parked; it is in git history). On
Linux, with Xvfb, Mesa's lavapipe and llvmpipe, and Python 3 with numpy and
Pillow, bgfx on lavapipe against OpenGL on llvmpipe:

```sh
python3 configure.py --pgo=off && ninja linux64
HALO_DATA_ROOT_SCRIPT=<script that makes a data root of links to the maps> \
python3 tools/renderer_gate.py --binary build/linux64/chupathingy --out gate \
  --xvfb :90 --env HALO_VULKAN_BLOCKLIST=false --maps <stock Xbox maps> \
  [--maps-ce <Custom Edition maps>] --repeat-first --rd-hash \
  --platform "Linux (bgfx on lavapipe, OpenGL on llvmpipe)"
```

Software rendering is fine for looks and says nothing about frame time,
which is measured on real GPUs before a platform's default changes.

bgfx's shaders are compiled for each backend (`tools/bgfx_shader_check.py`)
in the Build workflow (the nightly, test builds and releases).

`tools/picture_check.py` checks bgfx too: `--renderer bgfx
--reference-renderer gl` compares the build drawing with bgfx against the
same build drawing with OpenGL, at the pose list's spots.
