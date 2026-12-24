# Project Ark (Halo 3), the `--ark` test build

Halo 3 as it ships, in the 64-bit Windows, Mac and Linux builds and the
Android app, is on
[halo2.md](halo2.md#halo-3-beta). This page is about the older test build
only.

Project Ark (Halo 3) is Project Ark's second game ([ark.md](ark.md)): the
player's own Halo 3 maps, from the Xbox 360 disc or from MCC. It is built
only with `configure.py --ark`. So far it can be picked and its maps are
found; nothing of Halo 3 is loaded yet, and with it picked Halo plays as
before. More comes in pull requests of its own, and each one updates this
page.

## What is in

- The game can be picked by its `halo3` id.
- The player's maps are found in place (below), and the log says where.
- With it picked, the mode is on: games on other machines aren't joined, and
  machines from elsewhere are refused, as in Project Ark (Halo 2).
- A per-tick state trace, to check that a change still plays the same
  (below).
- The engine asks the mode for a Halo 3 map's level when one is asked for by
  name (below). No level is made yet.
- Its cache files are read, MCC's and the Xbox 360 disc's (below), and a
  check lists what each of the player's maps holds.

## Build it

The 32-bit Linux desktop build, with the mode:

```sh
python3 configure.py --portable --ark
ninja linux
```

Without `--ark` (every other build) the mode's code isn't compiled at all,
and Halo plays exactly as it does without it.

## Bring your own Halo 3 maps

No Halo 3 file ships, and none is downloaded, copied or written. The mode
reads the player's own maps in place, from the first of these that holds
them:

1. A `maps_halo3` folder in the data root: a copy of, or a
   link to, the maps folder of your own Xbox 360 Halo 3 disc, or of MCC's
   `halo3/maps`.
2. MCC's install in your Steam library (`halo3/maps`), read in place.

A folder counts once its `shared.map` has a Halo 3 header (the Xbox 360's:
big-endian, version 11; or MCC's: version 13, with no `textures.dat` beside
it, which Halo 2's MCC folder has) and one of Halo 3's own levels sits beside
it. The header alone isn't enough: MCC's Reach maps have the same one.

Never commit, attach or post game files, or pictures and recordings made from
them, in issues or pull requests.

## Try it

Pick it for one run with `--mode halo3`, or keep it picked with
`launcher.mode = "halo3"` in `config.toml`. The Play list doesn't offer it
yet (`ARK_HALO3_PLAYABLE` in `port/linux/include/ark_names.h`; a local build
can add `-DARK_HALO3_PLAYABLE=1` to see the row). In a run without the setup
screen, such as a headless one, `HALO_PACK_MENUS=halo3` picks it:

```sh
HALO_PACK_MENUS=halo3 build/linux/chupathingy --play
```

The log then says where the maps were found and that the mode is on:

```
ark: the player's Halo 3 maps are in maps_halo3
ark: Project Ark (Halo 3) is on (an early look: offline and split screen), its maps in /path/to/maps_halo3
```

or, without the maps, `ark: Project Ark (Halo 3) is picked, but its maps are
not here`. The game itself plays Halo.

To ask for a Halo 3 map by name (a split screen game on it, no menus):

```sh
HALO_PACK_MENUS=halo3 HALO_NETWORK_TEST=local:guardian@halo3 build/linux/chupathingy --play
```

The engine asks the mode for the map's level: a Halo 3 level has no cache
file, it is made in memory from the player's map as it loads. No level is
made yet, so the log says `ark: halo3: guardian could not be made playable:
...` and the game stays on its menu.

### Check your maps

The mode reads Halo 3's cache files (`port/linux/game/ark/h3_cache.c`):
MCC's as they are, the Xbox 360 disc's translated into MCC's layout in memory
(`h3_x360.c`: the header and sections big-endian, each tag rebuilt field by
field by the tables in `h3_x360_tags.inc`). To see that your maps read:

```sh
HALO_PACK_MENUS=halo3 HALO_ARK_H3_CHECK=1 build/linux/chupathingy --play
```

One line per map: its kind, how many tags it has and how many hold data,
its scenario, and how many scenarios, structure BSPs, bitmaps, models,
bipeds, vehicles, weapons and sounds it holds; a map that can't be read says
why.

### The 360 layout tables

`h3_x360_tags.inc` is generated: field offsets, sizes and byte-swap kinds of
each tag group on the 360 and in MCC, lined up by field name, from the
public Assembly plugins (XboxChaos/Assembly, used as a data-format map only).
`tools/h3_x360_tables.py` makes it again from Assembly at fd14ef3, byte for
byte (its docstring has the commands). Don't edit the file by hand: change the
generator, or the plugins' commit, and check the maps still read.

## Test a change

- `python3 -m pytest tools/test_ark_halo3_files.py`: where the maps are
  found, on made-up folders (no game file needed).
- `python3 -m pytest tools/test_ark_map_formats.py`: a map's format from its
  header (the 360's, MCC's), on made-up headers.
- `python3 tools/port_neutrality_check.py`: Halo itself must stay byte for
  byte the same. No game unit (`source/`) may differ.
- **Does it still play the same?** A build with `--ark` writes a per-tick trace
  of the game when asked (`port/linux/game/ark/ark_state_trace.c`):

  ```sh
  HALO_STATE_TRACE=before.csv HALO_PACK_MENUS=halo3 build/linux/chupathingy --play
  ```

  One row a tick per player: position, velocity, aim, vitality, weapon, and
  digests of every object's, actor's and the player unit's state.
  `HALO_STATE_TRACE_OBJECTS` and `HALO_STATE_TRACE_ACTORS` add a row per object
  and per AI actor. Play the same inputs before and after a change (a recorded
  game, or the scripted test input) and compare:

  ```sh
  python3 tools/state_trace_diff.py before.csv after.csv
  ```

  It prints the first tick and field that differ, or nothing and exit 0 when
  the runs agree. `python3 -m pytest tools/test_state_trace_diff.py` tests the
  tool itself.
- The CI tests (`.github/actions/linux-tests`) and
  `tools/test_determinism.py` (Halo's own replays).
- Code under `source/` is also built for the consoles: a change there needs
  `ninja xbox` before it is merged.
- **Hooks in the shared code.** A call from `source/` into the mode is one
  line, `ARK(code)` or `ARK_ELSE(with_mode, without)`
  (`port/linux/include/ark_hooks.h`): without `--ark` it is nothing, so each
  unit compiles line for line as before. A hook needing more than a line is a
  `#ifdef HALO_ARK` block calling into `port/linux/game/ark_mode.c`.
  `python3 -m pytest tools/test_ark_hooks.py` checks the macros and that every
  hook closes on its line.

## Where its Halo 3 knowledge comes from

- **The player's own maps.** Every count and offset is checked against the
  file.
- **Public data-format maps.** Assembly's public Halo 3 plugin layouts (field
  offsets and sizes) say where a tag's fields are; they are checked against the
  maps. ([permissions.md](permissions.md) lists it.)
- **Xenia's description of the 360's tiled textures**: one function,
  `tiled_offset` in `h3_x360.c`, restates Xenia's `GetTiledOffset2D` under
  its BSD-3-Clause license (`LICENSES/BSD-3-Clause-Xenia.txt`).

It does not use leaked source code, symbols or builds, decompiled code, MCC's
or the editing kits' shader source, or code read out of any of the game's
programs. No code, data or other file of Halo 3 or MCC is in the repository.
