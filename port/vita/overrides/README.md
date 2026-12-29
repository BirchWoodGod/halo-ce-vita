# Overrides of the game's files

**The submodule's pin.** `chupathingyce` is pinned to a local branch,
`birchwood-vita-093-chupathingy`: upstream's `release-093` (Chupathingy
0.9.3, 8e4f73f49) merged into `birchwood-vita-perf-2-chupathingy`, which
holds the Vita's console commits not yet upstream (the tick beside the
render, the Guide and overlay on consoles, the consoles' HTTPS game list,
the model parts, the decal batches, the mixer's blocks, the system keyboard,
the handheld detail settings, the console's level walks and tag lookups),
and one commit that lets a console with the Guide link without MCC maps.

Fixes the Vita needs in the game itself (the `chupathingyce` submodule), each
kept here as a whole copy of the fixed file until upstream has it, laid out
as the game is (the Switch port's arrangement). `port/vita/build.py`
compiles a `.c` override in the game file's place with the game file's
flags, and finds a header override first; the submodule stays at
upstream's commit. `diff chupathingyce/<path> port/vita/overrides/<path>`
shows each one's change.

## port/linux/src/posix_files.c

VitaSDK's newlib `struct stat` has whole-second times only (`st_mtime`, no
`st_mtim`), and there is no `dladdr`: the file times are read as seconds, and
a code address is described by its value alone (the program's map file,
`build/vita/warthog.map`, names it). `posix_seek` sets a position past 2 GB
on the file's own handle (`sceIoLseek`), as newlib's `lseek` has a 32-bit
`off_t` there: a disc image's maps lie past 2 GB (`xiso.c`). `#ifdef __vita__` only; nothing changes
for the other builds. Upstream PR candidate: "posix_files.c: newlib without
st_mtim or dladdr (the Vita)".

## port/linux/src/xbox_files.c

`d:\maps` read from a maps folder elsewhere on the card (`HALO_MAPS_ROOT`):
Halo CE Vita's own copy (`ux0:data/haloce-vita/maps`, or 1.2.0's
`ux0:data/project-ark/maps`), so a player who had it does not copy 1.7 GB
again. `#ifdef HALO_VITA_CONSOLE` only. Upstream PR candidate: a
`paths.maps` setting every build could use (a maps folder apart from the
data root).

And, when the game folder is on another card than the saves
(`port/vita/include/vita_folder.h`: an SD2Vita's `uma0:`, or `imc0:`), what
the game makes from the maps on `z:\` - the map cache files
(`z:\cache000.map` ...) and the Halo 2 and Halo 3 modes' caches
(`z:\halo2\`), hundreds of MB - goes beside the maps
(`HALO_CACHE_DRIVES_ROOT`); the profiles, the checkpoint and the rest of
`z:\` stay in the save root on `ux0:`. `#ifdef HALO_VITA_CONSOLE` only.

## source/objects/objects.c, objects.h, source/saved games/game_state.c

A still prop's node matrices left as they are when nothing they are made
from has changed (`HALO_CONSOLE_STATIC_SCENERY`, on in `build.py`): b30's
objects step 1-2 ms a tick less. Upstream PR candidate, prepared:
"Consoles: a still prop's node matrices kept when nothing they are made from
changed" (branch `birchwood-console-static-scenery`).

## port/linux/src/port_config.c

The Vita's own settings (a `HALO_VITA_CONSOLE` block: the lines drawn,
dynamic resolution, the touch buttons, the rear touch guard, gyro aim) and
its defaults for `tuning.object_cull_pixels` (8, Halo CE Vita's) and
`display.dynamic_light_limit` (4, Halo CE Vita 1.1.3's), and the rows of
`display.model_detail` and `display.object_shadows`
(`HALO_CONSOLE_HANDHELD_DETAIL`: Medium models and no object shadows on the
Vita). Its rows are
the port's (`tools/vita_menus.py`). Upstream PR candidate, prepared:
"Settings: the Vita's own, for its port's rows" (branch
`birchwood-vita-settings-rows`). The structure culling default this file
held before is upstream now (#1572). The collision overrides (#1620, #1624),
#1626 and #1583 went when upstream merged them.

`config.toml` stays in the data folder on `ux0:` when the game's data root is
the game folder on another card (`HALO_CONFIG_ROOT`, set by
`port/vita/host/vita_main.c`; `#ifdef HALO_VITA_CONSOLE` only).

## port/linux/src/xiso.c, xiso.h

The first start's import (`port/vita/setup`) checks a disc image before
anything is written (Halo's title ID in `default.xbe`, an Xbox `ui.map`;
Halo PC's maps refused with a reason that says so), asks for the copy's size
first (`xiso_check_image`), leaves the movies out (the Vita plays none yet)
and lets the player cancel (`xiso_extract_maps_with`); a copy that fails or
is cancelled removes what it wrote. The free space check is the Vita's own
(`XISO_EXTRACT_NO_SPACE_CHECK`). This copy is still the one made on the game
of Dec 2: 0.9.3's own `xiso.c` (the copy into `assets_halo`, its
`maps.partial` clean-up, Halo 2's and Halo 3's discs) is not merged into it
yet, and nothing in the Vita's build calls the functions it adds. Upstream PR candidate, prepared: "xiso:
check the disc is Halo's Xbox disc and that there is room, and let a copy be
cancelled" (branch `birchwood-xiso-import-checks`, with
`tools/test_xiso_import.py`).
