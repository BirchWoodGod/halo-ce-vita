# A native renderer interface

This is the plan for the renderer's second stage: the game's rasterizer
(`source/rasterizer/xbox/`) talks to a small interface of our own instead of
the Xbox's Direct3D 8. On the desktop and Android, bgfx is behind it. Each
console gets its own backend later, through the same interface.

Status: under way. `render_device.h`, its contract test and the transitional
backend (`render_device_d3d8.h`) are in, and a dozen calling files in
`source/rasterizer/xbox/` already draw through it. The native backends below
are still design. Nothing here changes how the game looks.

## Why

Today every draw goes through an imitation of the Xbox's Direct3D 8
(`port/linux/src/d3d8_gl.c`, 8,500 lines, with `d3d8_bgfx.inl`, 10,700 more,
included at its end). The game writes render states one at a time, and the
layer reads the whole device back at each draw, guesses what changed, and
guesses how long each piece of data lives. Most of the bgfx problems we see
come from those guesses, not from bgfx:

- Vertex data has no lifetime. The layer keys a cache on the draw's
  addresses, so the moving geometry the game writes into its ring buffers
  makes a new GPU buffer per draw, thousands a second, up to bgfx's handle
  limit (#2322, likely part of #1367).
- Pipeline state is rebuilt per draw from the device's state, so every new
  combination costs a Vulkan or Metal pipeline in the middle of play (483 on
  one b30 run on an RX 9070 XT, 8.3 s in all).
- Every vertex is staged as sixteen float4s, 256 bytes, whatever the game
  laid out. This costs memory and CPU time, and it can't go near a console.
- The Xbox's memory has to be watched page by page for writes, so the layer
  can tell when to upload again.

The game itself knows all of this when it draws. The interface lets it say so.

## What stays fixed

- The default is the best look we can give. HDR, high-resolution targets,
  real anti-aliasing, better filtering and lighting, and room for
  higher-resolution assets are part of the design, not added on later. Making
  things that are already on screen look better can be on by default. New
  things on screen (effects that were never there) go behind a toggle.
- The retail look stays one setting away, and it is exact. Xbox content (the
  original Xbox maps, Stubbs, Halo CE+ Xbox) in the retail look draws as
  retail. The draw-hash gate and picture checks run in that look and prove
  it. Nothing imitates the Xbox's API or hardware to get there. The renderer
  is platform code, not content.
- Per-content looks are material choices. Custom Edition maps draw the way
  Halo PC draws them, and MCC content the way MCC does. Each is a shader or
  material variant chosen by the content's profile. None of them is an
  emulation layer.
- The simulation. The determinism replay (#554, `tools/test_determinism.py`)
  stays identical at every step. The renderer never feeds back into it.
- The original Xbox keeps the real Direct3D 8 on the NV2A, at zero cost (see
  "Backends").
- No new OpenGL features. Today's OpenGL path stays frozen as a fallback
  until bgfx's own OpenGL backend covers the older GPUs (#1803).

## The interface

One header, `source/rasterizer/render_device.h`, prefix `rd_`. The header
is the reference: this section says why it's shaped as it is. It is C, with
plain types of fixed sizes. Handles are 32-bit numbers, 0 for none, and
nothing a backend may record holds a pointer, so a record can cross the
Switch's guest-to-host line.

### Objects and lifetimes

| Object | Lifetime | Made | Notes |
| --- | --- | --- | --- |
| `rd_buffer` static | until freed | at map load (BSP, models, the game's own buffers) | `rd_buffer_update` where the game writes one again (a map reloaded into the same memory, a stream it rewrites) |
| `rd_buffer` ring | the session | at start (the game's dynamic vertex and index buffers) | `rd_ring_write` gives space for `RD_FRAMES_IN_FLIGHT` frames. Never cached, never watched |
| frame memory | one frame | `rd_frame_alloc` | immediate-mode vertices, generated indices, a record's constants. Drawn from as the buffer `RD_FRAME_MEMORY`, by offset |
| `rd_texture` | until freed | `rd_texture_register`, where the content is | the game's memory, as the content laid it out: a Halo bitmap format, swizzled or linear, P8 with its palette, its byte order. `rd_texture_written` when the game writes it again, at `RD_PALETTE_LEVEL` for a P8 texture's palette (the game has one, the bump maps'; on the Xbox it's set on the stage the texture is sampled on). Or one the backend keeps the texels of (the game's bitmaps made at run time): registered with none, each level written through `rd_texture_map` and `rd_texture_unmap` (1.3) |
| `rd_target` | until freed | `rd_target_make` | the Xbox's own formats (ARGB8, R5G6B5 for shadows, D24S8 and its floating-point D24S8), RGBA16F for HDR; linear or not; samples; mip levels, each drawn as its own attachment. `rd_target_resolve` (into a chosen texture and level, cleared after if asked, as Xenos resolves) and `rd_target_copy` are explicit, and `rd_target_read` reads pixels back without waiting |
| `rd_vertex_program`, `rd_pixel_program` | the session | `rd_vertex_program_make`, `rd_pixel_program_make` | made and set apart, as the game does; see "Shaders and materials" |
| `rd_layout` | the session | `rd_layout_make` | a vertex layout's elements, made once |
| `rd_pipeline` | the session | from a pipeline key, ahead of time where it can be | see below |

Freed resources and written memory stay valid for `RD_FRAMES_IN_FLIGHT`
frames after their last use (2 on the Xbox and bgfx). A backend that keeps
more frames in flight keeps them longer itself.

### Byte order

Data is handed over as the game laid it out and never converted first. What
a map's cache file holds (vertices, indices, bitmaps) is little-endian, and
what the processor writes is in its own order. Each stream, each index
buffer binding and each texture says which it is. Every element of a stream
has the stream's order, which suits Xenos (its fetch constants swap per
stream) as well as GX2 (its formats swap). So the 360 and Wii U read map
data in place, and nobody stages 256-byte vertices.

The contract test pins layouts and values on big-endian PowerPC, but
offsets don't depend on byte order. The byte-order rules themselves are
checked by running a console backend against known data, when the first
one exists.

### Values

The setters take OpenGL's numbers, which are also the original Xbox's
Direct3D 8 values (`D3DBLEND_SRCALPHA` is `GL_SRC_ALPHA`, 0x302). Where
OpenGL has none, they take the Xbox's own lists (primitives, texture
addressing and filters, texture stage states, the pixel shader's render
states). So the Xbox's backend passes
every value on as it is, with no lookup. The pipeline key keeps each value
in a byte, as a small code from the header's `rd_*_code` helpers: that
lookup belongs to the backends that build keys, never the Xbox's. Target
formats are small codes with 0 for none. Textures keep their content's
format.

### State and pipelines

The game sets state through setters at the granularity it already uses,
and a draw draws with all of it. This is what lets the original Xbox stay
at (nearly) zero cost: there each setter is the Direct3D 8 call, or the
few, it stands for. The header has the full list:
- **Pipeline state:** vertex and pixel programs, the pixel program's words
  the game writes after setting it, layout, blend and alpha blend, color
  write, depth and depth-bias enable, stencil front and back, cull and
  front face, fill mode, line width, alpha to coverage.
- **The pixel variant** (what picks the shader a translating backend makes):
  alpha test and its compare, fog and its mode, each stage's alpha kill,
  color sign, texture coordinate index, color key and the kind of texture it
  samples (2D, cube or volume, filled at the draw from the samplers'
  textures), the pixel shader's texture modes, dot mapping and input
  textures, the combiner words the game wrote after setting the program,
  and an extensions word. The extensions word carries what only the game's
  code or content knows of a draw: the HDR glow kind (`halo_hdr_draw_kind`),
  OpenSauce's model and lightmap bits, and an MCC map's bump attenuation.
  The backend's own choices from the settings (per-pixel lighting, room
  above white, multisampling) stay out of it.
- **Per-draw values:** stencil reference, blend constant, alpha reference,
  fog color and range, depth bias amounts, texture factor, the combiners'
  and final combiner's constants, samplers, the stages' bump environment and
  color key colors, vertex constants (registers -96 to 95, the Xbox's
  numbering), the values of registers no stream feeds (the game's
  SetVertexData outside Begin and End), streams, indices.
- **Within a pass:** viewport with depth range, scissor, clears with
  rectangles.

On a modern backend the setters only note what changed. At a draw, the
pipeline part becomes an `rd_pipeline_key`: a packed, fixed-size struct
(vertex and pixel program and layout ids; the pixel variant's hash;
primitive, cull, front face, fill, color write, blend, depth, stencil front
and back, line width, alpha to coverage, depth bias enable; the targets'
formats, count and samples; reserved room), hashed once when it
changes and looked up in the backend's table. Every backend that builds
pipelines uses the same key type (bgfx, and later Xenos, GX2 and deko3d).

Ids in a key are numbers within one session. So a warm-up list, shipped per
map family (stock Xbox, Custom Edition, MCC, SPV3) or kept by the player,
never stores keys: it stores each pipeline's shader key, pixel variant and
layout with its state, as #2330's `s` lines do, and the backend makes the key
again when it reads the list at the loading screen. `rd_pipeline_prepare`
takes the key and the pixel variant, so it makes the shader the key names. A pipeline the list doesn't have is
made when first needed, logged, and added to the player's own list.

Two things on the Xbox cost a little, and both are measured on the console
before a file moves:
- Where the game sets one state of a group, such as one stencil operation,
  the Xbox's backend keeps the group's other states to set them again.
- Immediate mode (`Begin`, `SetVertexData`, `End`) becomes vertices in frame
  memory and a draw, where the Xbox wrote them straight into its push
  buffer.

### Shaders and materials

The game's two programs are made and set apart, as the game does
(`SelectVertexShader` and `SetPixelShaderProgram` at different times), and a
backend pairs them at a draw. A vertex program is the Xbox's microcode
words, plus the forms the game draws it in (immediate, lit per pixel, depth
bias, the Light effects'). A pixel program is the register combiners' 57
words, in the order of the Xbox's pixel shader render states. The game also
writes a few of those words after setting a program (`rd_set_pixel_word`).
The Xbox makes both as they are. The desktop translates them through
`nv2a_vsh.c` and `nv2a_psh.c` as today. The pixel variant (above) is what
picks the translated shader, as `xgpu_program_key` does today. Its 64-bit
hash is in the pipeline key. The hash only names the variant: a backend
keeps each pipeline's whole variant and compares it on a hit, so two
variants that hash alike still get their own shaders. Words the game didn't
write after setting the program are left out of the hash, so equal
variants always hash equal.
Each backend then takes its own last step: SPIR-V to Metal, HLSL or GLSL for
bgfx; HLSL for the 360; CafeGLSL for the Wii U; UAM for the Switch. A
software renderer reads the same words.

A look's options (per-pixel lighting, room above white) are the backend's
choices from the settings, never the game's. They aren't part of the `rd_`
draw hash, so the hash is the same in both looks. Later, pass by pass, an
authored shader can replace a translated one, as long as the picture checks
prove it gives the same pixels on Xbox content. The Halo PC and MCC variants
live beside it as their own programs.

### Passes and records

`rd_pass_begin` takes a description: up to four color targets
(`rd_capabilities` says how many a backend has) and a depth target, and
what to do with each one's pixels as the pass begins (keep, clear, anything)
and ends (keep, discard). A tiled GPU (the Switch's, a phone's, the 360's
EDRAM) uses those to avoid memory traffic. On bgfx a pass is a view, on
Vulkan a render pass, and on the 360 an EDRAM tile pass. The game's frame
is a fixed list of passes (the world, the first-person view, the motion
sensor, mirrors and water, shadows, the screen effects, the HUD and the
menus), in the game's order, as today.

A backend may record a frame instead of submitting it at once
(`_rd_capability_records_bit`). The record is a list of commands, each a
kind and the number of its record: pass begin (the pass description itself)
and end, clear, resolve, copy, query and timer begin and end, post, marker
push and pop, and draw. Nothing in them is a pointer. That suits
multithreaded submission (#1802) and the Switch's guest-to-host handoff.

The draw record (`rd_draw_record`) is modeled on the Switch's
`dk_commands.h`. It holds:
- the pipeline id;
- the indices, from a buffer or frame memory;
- in frame memory by offset: the vertex and pixel constants, the values of
  registers no stream feeds, and the stages' bump environment and color key
  values (only the water sets those, so it's usually none);
- the per-draw values, the viewport, depth range and scissor;
- the pass number and query slot;
- up to four streams and four samplers.

It is 292 bytes. Halo's draws use 1 to 4 streams; a backend that records
refuses a draw with more.

### Visibility tests, timers, read-back, markers

- Visibility tests: `rd_query_begin` / `rd_query_end` / `rd_query_result`,
  and from 1.7 `rd_query_finish` / `rd_query_poll`. Results come a frame or
  more later and are never waited for, as now (lens flares, the Library's
  lights); the original Xbox polls for its counts in the same frame, as it
  always has.
- GPU timers (the frame profiler) and pixel read-back (screenshots, picture
  checks, the HDR check) work the same way: slots, read later, never waited
  for.
- Markers (`rd_marker_push` / `rd_marker_pop`) name draws in GPU captures
  (Xcode, RenderDoc, PIX), and do nothing elsewhere.

### HDR and post

The scene draws into an `rd_target`: ARGB8, or RGBA16F with display.hdr.
The game's own screen effects stay the game's draws, in its order. The
port's own steps run where the game marks them with `rd_post`:
- `_rd_post_view_done`, after each 3D view: tone mapping, anti-aliasing
  (MSAA resolve, FXAA or SMAA) and OpenSauce's post-processing (only inside
  OpenSauce and SPV3 maps), before the screen effects and the HUD.
- `_rd_post_frame_done`, before the port's overlay.

The steps each one runs are built by the backend from the settings, at
start and on a settings change, never per frame. `rd_frame_end` presents
the picture in the output's encoding: SDR, HDR10 or scRGB. The original
Xbox runs no post steps.

### Growing it

`render_device.h` has a major and a minor version.
- **Minor raise:** adding a call, a value at the end of a list, a field at
  the end of a description, or a capability. An existing backend still
  builds, warning-free: a console's backend header states the minor version
  it implements (`RD_BACKEND_MINOR`), and a later minor version's calls are
  declared only for a backend that implements them. Game code that calls
  one does so inside the same `#if`. The contract test has a permanent
  fixture for this: an older backend builds warning-free, a newer one
  without the new call fails, and a call outside its `#if` fails.
- **Major raise:** changing a call's form, a layout, or a value. That's the
  change console repositories have to follow.

Descriptions start with their size (samplers and texture stages too), so a
backend can tell an older caller's description from a newer one. The
pipeline key keeps four reserved bytes and a byte of flags for a later minor
version's state. What only some backends can do (compute,
more color targets, two-sided stencil, BC7 read as it is, GPU timers) goes
in `rd_capabilities`, and the game asks before it uses it. That's how the
modern paths (bgfx's HDR, MSAA resolve, compute later) can grow without
breaking the consoles.

### Two looks, one pipeline

The retail look and the best look aren't two renderers. They use the same
passes, the same draw calls from the game, the same pipeline keys and the
same backend. A look is a small, fixed set of choices the backend reads
when it builds things, never per draw:

| Choice | Retail look | Best look (default) |
| --- | --- | --- |
| Scene target | the game's size, RGBA8 | the display's size or above, RGBA16F |
| Anti-aliasing | none | MSAA, or SMAA/FXAA |
| Texture filtering | the game's filters | anisotropic, trilinear |
| Lighting | per vertex, as the game sets it | per pixel, the light effects |
| Assets | the map's | higher-resolution replacements where present |
| Post | the game's screen effects only | tone mapping and HDR output, then those effects |
| New effects (glow, shadows, AO) | off | off, each its own toggle |

Each choice changes how a target is made, which shader variant a program
is translated to (an option the backend picks, such as per-pixel lighting),
or which steps `rd_post` runs. None of them changes what the game hands
over, and the `rd_` draw hash leaves look options out. So the draw hash,
taken at the interface, is the same in both looks.
The picture differs only in the best look, where it is meant to. The gate
checks pictures in the retail look, pixel for pixel against the last build.



## Backends

The backend is chosen at compile time. There are no function pointers, no
virtual calls and no extra indirection per draw.

- `render_device.h` declares every call, always, with `RD_API` in front.
  If `RD_BACKEND_HEADER` is defined (by the build), `RD_API` is
  `static inline` and that header, included at the end, defines every call.
  The declarations check its definitions: a call in another form fails to
  compile, and a missing one is a static function never defined. Otherwise
  `RD_API` is empty, and the calls are ordinary functions linked from the
  one backend the build compiles.
- Every call is made from one thread, the one that draws.
- The desktop and Android builds are to compile a bgfx backend of their own
  (a planned `port/linux/src/rd_bgfx.c`; today bgfx sits under the Direct3D 8
  front end, `d3d8_bgfx.inl`). The frozen OpenGL path stays behind the
  Direct3D 8 front end (below) until it is retired, so it needs no `rd_`
  backend of its own.
- A console port's `build.py` (loaded by `configure.py --console-port`) adds
  its include folder and `-DRD_BACKEND_HEADER="<rd_xbox.h>"`, or adds its
  backend's sources.

| Platform | Backend | Where it lives |
| --- | --- | --- |
| Windows, Linux, macOS, FreeBSD, Android | bgfx (Vulkan, D3D11/12, Metal, bgfx's OpenGL) | main; planned as `port/linux/src/rd_bgfx.c`, today `d3d8_bgfx.inl` under the front end |
| Original Xbox | `rd_xbox.h`: static inline functions onto the real Direct3D 8 | warthog-xbox |
| Xbox 360 | Xenos, direct (EDRAM targets, tiled textures, microcode cache) | warthog-360 |
| Wii U | GX2, direct | warthog-wiiu |
| Switch | deko3d (today's `host_dk.c`, its draw records) | warthog-switch, thelinkin3000's call |
| Legacy PC (JackT) | a software backend, if the per-pass shader keys suit it | his port |

The original Xbox's rules:
- Each call compiles to the Direct3D 8 call, or the few, the game makes
  today. The values are the Xbox's own, so nothing is looked up. Where the
  game sets one state of a group, the backend keeps the group's others:
  near zero cost, measured before a file moves. There's no per-frame
  allocation, and it adds no memory against the 64 MB target (300 KB free
  at join).
- Textures stay where they are: `rd_texture_register` hands the cache's
  swizzled memory (P8 with its palette, 8- and 16-bit formats) to Direct3D 8
  as it is, with no copy.
- Ring buffers are the game's own dynamic Direct3D buffers, locked with
  NOOVERWRITE as now. Pipeline keys aren't built there.
- Its compiler (clang, gnu89, Microsoft compatibility with the 2003
  compiler) takes the header's `stdint.h`, `static inline` and
  `_Static_assert`. The contract test builds with those flags.
- What it does with Direct3D 8 outside drawing (InsertCallback,
  KickPushBuffer and fences, PersistDisplay, the vertical blank callback)
  stays in its platform code.
- Gate: the Xbox build compiles at every step (`ninja xbox`, or the
  self-hosted SDK runner), its image and fixed memory do not grow (the boot
  heap lines in debug.txt), and its frame times do not drop on hardware
  before a moved file ships in a Warthog build.

The 360 and Wii U are big-endian and get no bgfx (`bx` refuses big-endian).
Their backends come later through the same header. Until then, every shared
change must keep compiling for them.

### Console code and the repositories

Main keeps the shared game, `render_device.h`, a contract test, and the
desktop and Android backends. Each console repository pins main as a
submodule and implements the interface in its own tree. This means fewer
console `#ifdef`s in main's renderer path.

- Interface changes: `render_device.h` carries `RD_INTERFACE_MAJOR` and
  `RD_INTERFACE_MINOR`. A backend states what it implements
  (`_Static_assert(RD_INTERFACE_MAJOR == 1 && RD_INTERFACE_MINOR >= 0, ...)`),
  and its build defines `RD_BACKEND_MINOR`. A console repo that bumps its
  submodule past a major change fails to compile right away, at that line.
  A minor change still builds, with no new warnings.
- The contract test (`tools/test_render_device.py`) compiles a stub backend
  both ways (backend header, and plain functions) for 64-bit and 32-bit,
  little- and big-endian targets, with the original Xbox's flags among
  them, and with GCC (the host's, devkitPPC's) where there is one, with
  unused-function warnings as errors. It pins every layout's size and field
  offsets and every list's values, and checks that every declared call is
  defined and used. It runs on every pull request, needs no SDK, and fails
  without clang rather than skipping.
- Changes flow one way, from main into the console repos, as now.

What would move out of main later, once each console's backend exists
(nothing moves in this work):
- `port/linux/include/console_renderer.h` and `port/linux/src/d3d8_console.inl`
  (the 360's native renderer under the Direct3D 8 device) go to
  warthog-360, replaced by its `rd_` backend.
- The `HALO_CONSOLE_GPU_RESOURCE_HOOKS` parts of `d3d8_resources.c`
  (buffer renaming, busy resources) go to the consoles that use them.
- Console branches in `d3d8_gl.c` (83 console checks today) and
  `xbox_textures.c` go once the consoles no longer build the OpenGL path.
- In `source/rasterizer/xbox/`, the `HALO_XBOX_CONSOLE` and `HALO_CONSOLE`
  checks in eleven files (`rasterizer_xbox.c` has 18,
  `rasterizer_xbox_screen_effect.c` 13). The ones that pick a code path by
  platform become backend calls, and the ones about budgets become
  capability queries (`rd_capabilities`).

## Migration

### The Direct3D 8 front end, meanwhile: the transitional backend

Until `rasterizer_xbox.c` moves (group 7), every calling file shares one
device with the files not yet moved: a moved file sets some of a draw's
state, and `rasterizer_xbox.c`'s helpers set the rest (the blend function,
the textures, the vertex and pixel shaders). So the files move in two
stages.

1. **Now: the transitional backend.** A moved file includes
   `source/rasterizer/render_device_d3d8.h` instead of `render_device.h`.
   It's a backend header (every call static inline) that makes each `rd_`
   call as the game's own Direct3D 8 calls.
   - On the original Xbox those are the Xbox's Direct3D 8: the same calls
     the file made before, at no cost. Its only memory is one frame memory
     ring the size of the largest draw a moved file makes from it, and one
     layout table, for all moved files (`render_device_d3d8.c`).
   - Everywhere else they go to the Direct3D 8 front end (`d3d8_gl.c`)
     and the backend under it (bgfx, OpenGL, a console's), as the unmoved
     files' do. No console repository changes for a move.
   - A draw from frame memory is replayed as the game's immediate mode
     (Begin, SetVertexData, End), so the ring only holds one draw, and
     what `rd_frame_alloc` gives is valid until the next allocation, not
     for `RD_FRAMES_IN_FLIGHT` frames. An element can be held (1.6): given
     only at the vertices that say so, as immediate mode's registers keep
     a color from one vertex to the next. The ring is 256 bytes in a
     console's build and 8 KB with the developer's debug tools (the debug
     line strips).
   - A call with no Direct3D 8 form yet (targets, passes, programs,
     ring buffers, textures where they are) logs an error and does
     nothing. Each gets one when the first file that needs it moves.
   - A visibility test is the Xbox's, its slot the test's index. 1.7 adds
     the two calls the lens flares read them back with: the end that says
     whether it failed (`rd_query_finish`), and a read that never waits
     (`rd_query_poll`: known, pending, or the failure's code, with the
     number of the test the count is of). A console that waits for a count
     (the original Xbox's) polls until it's known, as before.
   - A texture or a static buffer is the Direct3D 8 resource the files not
     yet moved bind or draw from (a bitmap's or a buffer's hardware
     format): its handle is the value that field holds. A static buffer is
     made with no data, then mapped, written and unmapped (1.5), which here
     is the buffer made, locked, copied into and unlocked as
     `rasterizer_xbox_hardware_geometry.c` did.
     The textures the game makes at run time (`rasterizer_bitmap_new`) are
     ones the backend keeps the texels of: registered with none, then each
     level mapped, written and unmapped (1.3), which here is the managed
     texture made, locked and unlocked as before.
   - A buffer can be registered where it is (1.8), over the game's own
     memory, as the decals keep their vertex cache in the game state: here a
     Direct3D 8 header in the game's heap, registered over that memory, as
     the file made it. A buffer's bytes are mapped saying how (1.8): a
     start (`_rd_map_discard`, the Xbox's lock with no flags, which waits
     for the GPU; a native backend gives the buffer new memory instead) or
     bytes no draw already made reads (`_rd_map_no_overwrite`, the Xbox's
     read-only lock, which leaves the wait out). The values are the Xbox's
     lock flags, so the game's locks keep their flags exactly.
   - A stream from a buffer is SetStreamSource at once, from offset 0 (the
     draw's first vertex, or its indices' base, says where), and a draw
     from it is DrawVertices, the call DrawPrimitive makes. A draw from a
     buffer always sets its layout, so that its stream can be read on its
     own by a native backend, even though the transitional backend draws it
     with the vertex shader's declaration, which the game's helper sets
     until `rasterizer_xbox.c` moves. The layout counts in the pool like
     any other. Each layout is checked against the vertex shader
     declaration of its vertex type (register, format, offset, stream),
     and each stream's stride against the type's size, by the call trace
     (below), since nothing else reads it yet. A vertex type with no
     declaration of its own (the uncompressed environment and model, which
     are compressed before they're drawn) has no layout, so a stray draw of
     one fails on a native backend instead of reading garbage. A value
     a register no stream feeds can be given in a vertex format (1.8), as
     the game's SetVertexData4ub, 4f, 2s and Color give it.
   - A word of the pixel shader written over the one the game's helper set
     (`rd_set_pixel_word`: the models' combiner words, constants and fog
     colors between draws) is the Xbox's pixel shader render state of that
     number, written as the file wrote it.

   A moved file writes exactly the states it wrote before, no more. Where
   an `rd_` setter covers more state than the file set, it uses that
   setter's parts form, which sets only the parts named: the sampler's
   (1.1), the cull, depth, blend and texture stage's (1.2), and the alpha
   test's (1.4). Nothing a
   file didn't set changes for the draws after it, whatever the context.
   Depth-bias amounts are passed shaped like the game's z bias, so they go
   through `D3DRS_ZBIAS` as before, and a z bias that varies is set as the
   whole number it is (`rd_set_z_bias`, 1.6).
2. **Later: native backends.** Once `rasterizer_xbox.c` has moved, the
   bgfx backend implements `rd_` itself and the Direct3D 8 front end is
   turned around onto it, for the frozen OpenGL fallback only. Each
   console's backend follows in its own repository.

The gate for each move, in two parts:

1. **The call trace (the primary gate).** `tools/test_render_device_calltrace.py`
   builds the file as it was before its move (a copy kept in
   `tools/tests/render_device/calltrace/base/`) and as it is, links each
   with the same logging stand-in for the Direct3D 8 layer (the port
   header's inline locks and unlocks included) and a driver that runs the
   file's paths with fixed inputs and injected failures (failed and empty
   creates, failed locks and unlocks), and requires the two traces to be
   identical: every resource made, lock, copy, unlock, render and texture
   stage state, constant and release, in order, the game's lock operation
   at each, and the render states at the end. This shows the move is exact
   for every path, including those no map reaches in a test run (menus,
   cube and volume textures, failed calls). Its `--self-test` shows it
   catches one-line changes (a state in the wrong slot, an unlock dropped,
   a lock flag, a field written wrong, the lock operation). It runs in CI's
   Linux tests, against the 32-bit Linux build. A moved file adds its
   driver and its copy from before the move. The driver reaches every
   kind of draw the file makes: a file makes each layout lazily, at its
   first draw of that kind, and the call trace sums the layouts the
   drivers made against the transitional backend's one pool, so a draw
   kind a driver misses is a layout the sum doesn't count. Each draw from
   a buffer also notes, outside the trace, its vertex type (which the
   driver names), its layout and its strides, and the call trace checks
   them against `vertex_shader_declarations` and
   `rasterizer_vertex_type_sizes`.
2. **The A/B (end to end).** The `rd_` hash before and after identical on
   a10, b30 and d40 (and a level that draws the file's draws, if those
   three don't), and the draw hash too, on the ticks where two runs of the
   unmoved build agree.
   bloodgulch (solo, 600 ticks) varies from run to run in one build: what
   streams in on its own time changes some draws' vertex data, so about a
   third of its ticks take two to nine forms, and now and then a whole run
   takes a rarer course from tick 380 on. There the A/B is a set check:
   `tools/tests/draw_hash_forms/bloodgulch.json` holds every form (draw
   hash and `rd_` hash) each tick took over 31 base runs, and
   `tools/draw_hash.py inside` requires three runs or more of the moved
   build. It fails on a tick outside the forms in every run, and when at
   least two of the runs have more ticks outside than a base run left out
   of the others had (`max_outside_per_run` in the fixture, 2: 29 of the
   31 base runs have 0 to 2, and the two that took a course no other run
   took have 10 and 130). The first rule alone misses a change seen only
   on the draws that vary, which lands on other ticks in each run; the
   second catches it, since noise touches a tick or two and a real change
   shows in every run. One run over the count alone isn't a fail: 2 of 31
   base runs took a course no other took, so a run takes a course the
   fixture lacks about 6.5% of the time (2/31), and one of three runs would
   about 18% of the time (1 - (29/31)^3); two of three, about 1%. (Two base runs share a tick
   outside in 4 of 465 pairs, so one run's tick outside isn't a verdict.)
   A tick outside is traced draw by draw before anything is called
   noise, and a move that touches streamed geometry (models, particles)
   traces every run's ticks outside, not only those the rules fail on.
   The forms are
   the unmoved build's: a change that draws differently anywhere on the
   map (a shader, the loader) records them again
   (`tools/draw_hash.py forms`, 8 base runs or more, some of them two at
   a time: ten runs one at a time took none of the rarer courses, and one
   of six run in pairs did).

A moved file no longer has the retail object's shape: its Direct3D 8 calls
come through the backend's inline functions, not the retail build's
out-of-line wrappers, so it drops out of retail object matching.

**Paused 12-03**, at interface 1.9: groups 1 to 3 have moved, and in group
4 the models and active camouflage; the shadows' move waits on a branch
(`renderer-native-shadows`), and `models/models.c` (a static buffer read
back on the CPU, which the interface has no form for yet) is next.

The 29 files that call Direct3D 8 to draw, in the order they move. Leaf passes go
first so the pattern gets proved, the dynamic geometry next, then the
biggest passes, and resource creation last.

1. `rasterizer_xbox_text.c`, `rasterizer_xbox_hardware_bitmaps.c`,
   `rasterizer_xbox_plasma_energy.c`, `rasterizer_xbox_hardware_geometry.c`,
   `rasterizer_xbox_debug.c`
2. `rasterizer_xbox_widgets.c`, `rasterizer_xbox_motion_sensor.c`
3. `rasterizer_xbox_draw_primitives.c`, `rasterizer_xbox_dynavobgeom.c`,
   `rasterizer_xbox_decals.c`, `rasterizer_xbox_detail_objects.c` (the
   rings: their buffers become `rd_` rings here)
4. `rasterizer_xbox_models.c`, `rasterizer_xbox_active_camouflage.c`,
   `rasterizer_xbox_shadows.c`, `models/models.c`
5. `rasterizer_xbox_environment.c`, `rasterizer_xbox_environment_fog.c`,
   `rasterizer_xbox_water.c`, `rasterizer_xbox_lights.c`
6. `rasterizer_xbox_transparent_geometry.c`, `rasterizer_xbox_screen_effect.c`
7. `rasterizer_xbox.c` (device start, frame, targets),
   `rasterizer_xbox_vertex_shaders_initialize.c`,
   `rasterizer_xbox_vertex_shaders_runtime.c`, `interface/progress_bar.c`,
   `interface/missing_maps_screen.c` (a console's screen for missing
   maps: it draws to the primary target and needs its size, which come
   with the targets). When the targets move, the screen copies that the
   moved files still make through `rasterizer_xbox.c`'s helpers (bind the
   primary target as a texture, draw into the secondary, switch back)
   become interface calls: end and resolve the pass, begin a new one
   without loading, and resume the primary. The test case is
   `rasterizer_active_camouflage_cache_primary_render_target`
   (`rasterizer_xbox_active_camouflage.c`).
8. `cache/xbox_texture_cache.c`, `cache/cache_files_windows.c` (resources),
   `bink/bink_playback.c` (its frames are a texture where it is, over memory
   of its own: registering one, and where its Direct3D 8 header lives,
   inside the Xbox's address window on a 64-bit build, are decided with the
   texture cache's)

`interface/marketing_and_strategic_business_development.c` stays on
Direct3D 8 as platform code too. Its only Direct3D 8 call is
`PersistDisplay`, which keeps the picture on the screen while the console
starts another program (the dashboard, the demos), and render_device.h
already leaves that to the original Xbox's platform code.

`rasterizer_xbox_profile.c` stays on Direct3D 8 as platform code. Its only
Direct3D 8 call is `InsertCallback`, which runs its own callbacks when the
GPU reaches a point; the original Xbox keeps that in its platform code (as
above), and the port runs them at once. When the native backends arrive,
the profiler is rewritten onto `rd_timer_*` as a feature of its own, since
that changes what it measures; it isn't a move.

When the last file has moved, the Direct3D 8 front end and the memory watch
are no longer used on the desktop. They stay only as long as the frozen
OpenGL fallback needs them.

### Rings: the dynamic geometry

The game writes its moving geometry (particles, the debug lines, models'
vertices made on the CPU, the dynamic triangles) into rings it lays
out itself (`rasterizer_xbox_draw_primitives.c`): one ring of 16-bit indices
and one of vertices per vertex type, each a `_rd_buffer_ring`. The game hands
out a frame's room in each from its start, in order (a buffer's start vertex
and count), and draws from those offsets: a draw's first vertex, an indexed
draw's first index and base vertex. That bookkeeping stays the game's.
What the interface adds is what each write means:

- The frame's first write into a ring is a start, `_rd_map_discard`: no
  draw made after it reads what the ring held before. Each later write that
  frame is `_rd_map_no_overwrite`: bytes no draw already made reads.
  Each window of a split screen starts the triangles over; with the split
  screen's shared vertices (`splitscreen_VB_optimization_enabled`), a later
  window writes its vertices after the earlier windows' room with no start,
  and without it each window starts them over too.
- The original Xbox's backend (and the transitional one) locks the ring with
  the game's own flags: none at a start, which waits for the GPU to be done
  with the buffer, and `D3DLOCK_READONLY` after, which doesn't wait. The
  game's lock operation (`rasterizer_globals.current_lock_operation`) is set
  around each lock as before. So the Xbox makes exactly the calls it made.
- A native backend never waits and never watches memory. At a start it
  gives the ring new memory, the size the ring was made with. A ring can
  start more than once in a frame: each window of a split screen starts
  the triangles over, and without the shared vertices the vertex rings
  too, so up to 4 starts in one frame. So each start takes fresh space
  from a per-frame transient pool, or a ring keeps (the most starts in a
  frame) x (`RD_FRAMES_IN_FLIGHT` + 1) copies, which is 4 x
  (`RD_FRAMES_IN_FLIGHT` + 1) with the split screen. Only
  `RD_FRAMES_IN_FLIGHT` + 1 copies is too few: a frame's 4th start would
  reuse the copy its 1st start's draws still read. Writes after a start
  land in its memory at the game's offsets. A draw's stream or indices
  from the ring capture the memory of the ring's latest start **when the
  draw is made**, not when it is submitted, so a later start in the same
  frame doesn't move the draws made before it. Nothing is cached by
  address and nothing is converted per
  draw: a ring is a stream as the game laid it out, so a backend uploads
  the bytes written (or writes them in place, in memory the GPU reads) and
  binds them with the vertex layout. This is what ends #2322's churn: the
  Direct3D 8 front end had to guess from addresses that the game was
  rewriting one buffer, and made a GPU buffer per draw.
- The ring of unlit vertices has a spare the game writes on odd frames
  instead (`fps_accumulation_frame_index`): two rings, each with its own
  starts.
- `rd_ring_write`, where the backend lays a ring out itself, stays for
  callers that have no offsets of their own; the game's rings don't use it.
- A buffer that is rewritten whole now and then, like the detail objects'
  vertices at each new cell, is a ring too: a start, and drawn from until
  the next.

### Steps

| Step | What | Fixes |
| --- | --- | --- |
| 1 | This document | |
| 2 | Dynamic geometry streams per frame: the vertex cache keeps a range from its second draw on (the same frame counts; the shader prep pass keeps at the first), never keeps the game's dynamic buffers, converts rewritten ranges in place, and caps its count | #2322, part of #1367 |
| 3 | Pipelines made at the loading screen from a shipped list per map family (shader keys with their state), and the shader prep pass's repeats skipped | the first-run hitches in #1367 |
| 4a | `render_device.h` and its contract test (nothing calls it yet) | |
| 4b | Each draw the Direct3D 8 front end hands bgfx lowered to what `render_device.h` describes, and the `rd_` draw hash taken from it (no file moved) | |
| 4c... | One calling file per pull request, in the order above, through the transitional backend (`render_device_d3d8.h`) | |
| later | Native backends (bgfx's `rd_`, the front end turned around onto it), native vertex layouts (no 256-byte staging), console backends, OpenGL retired | #1803, #1805 |

Steps 2 and 3 stay below the Direct3D 8 line. They change no game file
and no other platform.

## Gates, for every step

- The draw hash (`tools/draw_hash.py`, #1553), in the retail look, on b30
  and d40 at least, with `--repeat`. These steps change the shared renderer
  core, which is when the draw hash is needed ([renderer-gate.md](../renderer-gate.md)). Below the Direct3D 8 line (steps 2, 3, 4a, 4b) the `stream` and
  `set` hashes must be identical. Once files move, the hash is taken at the
  `rd_` line too (an `rd_` draw hash, added in 4b). A moved file must give
  the same `rd_` hash as its unmoved self.
- Pictures in the retail look: bgfx before and after, pixel for pixel on Metal and on lavapipe
  (`debug.screenshot_every` under `debug.fixed_step`, or
  `tools/picture_check.py`). OpenGL unchanged.
- The determinism replay identical. It needs maps, so no CI job runs it: it
  runs on a machine that has them (`tools/safety_net.py`), not on every pull
  request.
- Builds: macOS, Linux, Windows, Android in the nightly (the pull request's own
  CI builds 32-bit Linux and the 64-bit Linux server), `ninja xbox` for the
  original Xbox, the 360 and Wii U configure-and-compile for any shared file
  touched, and the contract test.
- Numbers, before and after, in the pull request: vertex buffer handles,
  buffers made and let go per minute, frame time (average, p99, frames of 50
  ms or more), pipelines made during play, and on the Xbox, frame time and
  free memory at join.

## Open questions

- JackT's software renderer: does a per-pass shader key suit it, or does
  it sit at `rasterizer.h` instead? Still to be asked. The files move
  without waiting for it: a per-pass key it needs can come in a minor
  version.
- The Switch's record layout: it's thelinkin3000's renderer, so he decides
  whether `host_dk.c` adopts the shared record.
- The 360's GPU-side stall (53-75 ms late in the hangar) has to be profiled
  before its backend is designed.
