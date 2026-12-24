# Project Ark (the `--ark` test build)

Halo 2 and Halo 3 as they ship, in the 64-bit Windows, Mac and Linux builds
and the Android app, are on [halo2.md](halo2.md). This page is about the older test build only.

Project Ark is an early mode. Project Ark (Halo 2) plays Halo 2's maps from
the player's own copy of Halo: The Master Chief Collection on this engine
(`port/linux/game/ark_mode.c`, `port/linux/game/ark`). It is built only with
`configure.py --ark` (the 32-bit Linux desktop build) and is not playable
yet. Its code is BirchWoodGod's, relicensed to this project's license
([permissions.md](permissions.md)).

Project Ark (Halo 3), the `halo3` id, finds the player's own Halo 3 maps
(the Xbox 360 disc's or MCC's) but loads nothing of them yet: what is in, how
to try it, and where its Halo 3 knowledge comes from:
[ark-halo3.md](ark-halo3.md).

## Where its Halo 2 knowledge comes from

No Halo 2 file ships, and none is copied or written: the maps, bitmaps and
sounds are read at run time from the player's own copy. The mode looks in a
`maps_ark` folder in the data root first (a copy of, or a link to, MCC's
Halo 2 maps folder), then in MCC's install in your Steam library.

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
