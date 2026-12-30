# Project Ark

Project Ark is the name for Chupathingy's Halo 2 and Halo 3 compat layers.
The code started as BirchWoodGod's and is relicensed to this project's license
([permissions.md](permissions.md)). It lives in `port/linux/game/halo2` and
`port/linux/game/halo2_mode.c`. It is built with `configure.py --halo2`: the
64-bit desktop builds, the Android app and the Halo 2 server.
[halo2.md](halo2.md) covers playing it.

## The old test build

Until 0.9.3a there was a second copy: the `--ark` test build of the 32-bit Linux
game (`port/linux/game/ark`, `port/linux/game/ark_mode.c`,
`port/linux/src/ark_files.c`). It came from a later snapshot of
project-ark-dev than `halo2/` did. No release, CI job or console used it, and it
was never playable, so it has been retired. `halo2/` is the one line. The parts
of the old build still worth having moved into `halo2/`:

- **The per-tick state trace** is `port/linux/game/halo2/h2_state_trace.c`
  (`HALO_STATE_TRACE=<file>`, off by default). Compare two runs with
  `python3 tools/state_trace_diff.py before.csv after.csv`.
- **The Halo 3 map check** is `port/linux/game/halo2/h3_cache_check.c`. With
  `HALO_H3_CACHE_CHECK=1` and Halo 3 mode on, it logs one line per map in the
  Halo 3 folder: its kind, its tags, its scenario, and how many of a few tag
  groups it holds. It is off by default.
- **The worker threads' start under a lock**
  (`port/linux/game/halo2/mt_pool.c`, `tools/test_worker_pool_start.py`).

A `maps_ark` folder from the old build is left where it is.

## Where its Halo 2 knowledge comes from

No Halo 2 file ships, and none is copied or written: the maps, bitmaps and
sounds are read at run time from the player's own copy.

What the code knows of Halo 2 comes from:

- **The player's own MCC maps.** Tag and block layouts are read from them,
  and every count and offset is checked against the file.
- **The Halo 2 Editing Kit** (H2EK, Microsoft's public mod tools): its tag
  field names, its script functions' documentation, and how Halo 2 behaves in
  its tag test.
- **The Halo 2 decompilation**
  ([kirklandsig/halo2-decompiled](https://github.com/kirklandsig/halo2-decompiled)):
  what its recreated functions show Halo 2 does. The comments use its names
  from after its provenance clean-up of 2026-10-04 and its retail Xbox
  addresses, and no code of it is copied here.
- **Watching the games play**: Halo 2 on the original Xbox and in MCC.

It does not use leaked source code, leaked symbols, linker maps or program
databases, internal or unreleased builds, or confidential documents. No
binary, shader text or other data of Microsoft's is copied into the code.

A few behaviors (Halo 2's bloom, some cinematic and script effects, an
object's random constant and one medal) were matched to MCC's by watching
it play.

## Where its Halo 3 map reading comes from

- **The player's own maps.** Every count and offset is checked against the
  file.
- **Public data-format maps.** Assembly's public Halo 3 plugin layouts (field
  offsets and sizes) say where a tag's fields are. They are checked against the
  maps. `tools/h3_x360_tables.py` writes `port/linux/game/halo2/h3_x360_tags.inc`
  from them ([permissions.md](permissions.md) lists it).
- **Xenia's description of the 360's tiled textures**: one function,
  `tiled_offset` in `port/linux/game/halo2/h3_x360.c`, restates Xenia's
  `GetTiledOffset2D` under its BSD-3-Clause license
  (`LICENSES/BSD-3-Clause-Xenia.txt`).
