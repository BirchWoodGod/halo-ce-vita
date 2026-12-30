# Halo 2: the native tag core

Halo 2's maps read the way Halo 2 reads them: in place, a tag is a pointer.
This is the first piece of reading Halo 2 without a level build (#4373,
#4376). It lands beside the build and changes no gameplay. The build still
makes every level; nothing calls the core yet except its test.

Halo 3's half, and the shared layer, are in docs/halo3-native.md.

The code: `port/linux/game/halo2/h2_tags.h` and `h2_tags.c` (Halo 2's
own), on `port/common/native/game/native_tags.c` (the tag table, shared with
Halo 3) and `native_pages.c` (a compressed file inflated where it is read,
shared too). The test: `tools/test_h2_native_tags.py`.

## How Halo 2 loads a map

From Kirk's Halo 2 decomp (kirklandsig/halo2-decompiled, commit f0ed32ff):

- `cache_files_load_map` (map_tags_and_load_progress.cpp) reads the tag
  index to the bottom of the tag memory and the tag data to its top. There
  is no fixup and no byte swap. Every pointer in the tags is already an
  address in that memory, which begins at 0x80061000 on every retail map.
- `cache_tag_instance_get` (cache_tag_instances.cpp): a datum's low 16 bits
  are the slot, and the whole datum must match the slot's. A tag is its
  entry's address. `cache_tag_get_in_group` also takes either parent group.
- `cache_files_load_structure_bsp` reads a structure BSP to its own address,
  between the index and the tag data, and points the BSP's and lightmap's
  tags into it. `structure_change` (scenario_structure_change.cpp) loads one
  BSP at a time; they all share one address.
- A block and a reference are 8 bytes each (tag_links.h).
- Geometry is read when it is drawn (geometry_cache_blocks.cpp) and bitmaps
  are used as they are (texture_cache_bitmaps.cpp). The real work at load is
  the physics shapes (map_physics_shapes.cpp) and the BSP change.

## The two sets

**Xbox (cache version 8).** The file is mapped read-only. Nothing is read
into memory and nothing is converted. A stored pointer is turned into a
place in the file by subtracting its span's base: the index's (0x80061000),
the tag data's (the base plus the resident size, less the tag data's size),
or the loaded BSP's. The Xbox's words are little-endian, as ours are.

**MCC (cache version 13).** MCC kept the Xbox's 32-bit layout: the same
8-byte blocks and references, little-endian. But everything after the
0x380-byte header is deflated in 256 KB chunks, so it cannot be mapped as
it is. `native_pages` reserves the whole inflated image once (address space,
not memory) and inflates a chunk the first time a read touches it. A
pointer stays good until the map is closed. Every MCC map lists all 23,131
tags of the game. A map's own tags have data; the rest are shared.map's,
which opens beside it into the same reserved range.

## Which layout we read

The Xbox's. Halo 2's game code in Kirk's decomp reads the Xbox's structs,
and Halo 2 plays by the Xbox's rules on both sets (#4372). So the game code
we bring over from the decomp can read a tag as it is on either set.

Only three groups are laid out differently on MCC: `phmo` (its Havok shapes
carry a 32-byte header where the Xbox's carry 16), `lsnd` and `char`. On MCC's
set these are read through `h2_tag_layout_*`: you ask for a field at its
Xbox offset and get MCC's place for it. The tables are the ones the level
build already uses (h2_xbox_tags.inc), read the other way. Every other
group is the same on both sets, so there is nothing to convert.

The other choice, MCC's layout with the Xbox's set translated, is what the
level build does today. It costs a copy of every translated tag at open and
puts the decomp's code on structs it never read.

## Shared and per title

Shared with Halo 3 (`port/common/native/game/`):

- `native_file_map`: a file mapped read-only (a read into memory where a
  system can't map).
- `native_tags`: the tag table. Each tag's group and parents, salt and
  definition; `native_tag_get`, `try_get`, `index`, `is_group`, `next`,
  `find`, names. Halo 2 fills it from its own index.
- `native_tag_key`: the name keys for the network, the same scheme as #4372
  (FNV-1a over the group and the lower-cased name).
- `native_pages`: a compressed file's image inflated where it is read.

Halo 2's own (`h2_tags.c`):

- the two headers and indexes, the names and string ids (the index in the
  low 24 bits);
- the pointer rule. One straight rule can't cover the Xbox's three spans,
  so `h2_tag_pointer` tries each span in turn. The table's own rule is the
  tag data's, where every tag root lies;
- blocks and references (8 bytes), `h2_tag_block`, `h2_tag_reference`;
- the structure BSPs, one at a time on the Xbox, as the original does;
- `h2_tags_word_set`: a word of our own over a tag (the title update's
  values, the Xbox's rules on MCC's files). On the Xbox's set the page is
  made the process's own copy (the file is never written); on MCC's set the
  inflated image is written.

Windows doesn't map files yet (see docs/halo3-native.md): there the Xbox's
file is read into memory and MCC's image comes from the heap. Everything
else works the same.

## What the test shows

`tools/test_h2_native_tags.py` compiles the core and the level build's
reader (h2_cache.c) as the 64-bit builds do, and opens the twelve maps the
Xbox shipped with on both sets.

- The tag table matches the build's reader tag by tag: group, datum, name
  and size, and a wrong salt names no tag. Every tag's bytes in place match
  what the build's reader gives, byte for byte. The loaded BSP's collision
  matches too.
- The netgame items and flags give the build's lines (h2_level.c's
  "netgame item" and "netgame flags" lines), read through the build's
  reader and through the core.
- Across the two sets: starting locations, netgame flags and netgame items
  agree element by element. A reference is compared by its tag's name.
  2,761 of 2,762 elements are byte for byte the same; one of Beaver Creek's
  flags differs in the last bit of a float, within MapDiff's tolerance.
  Beaver Creek's two teleporter exits are the title update's on MCC. The
  update's words are written over the Xbox's (`h2_tags_word_set`), and then
  they agree.
- 809 physics models present on both sets agree on their rigid bodies'
  mass and center of mass and their spheres' and boxes' sizes and places,
  with MCC's read through its layout.

## Numbers

On an M-series Mac, files on NVMe, warm cache:

| | Xbox, core | Xbox, build's reader | MCC, core | MCC, build's reader |
|---|---:|---:|---:|---:|
| Open | 0.3 ms | 3.2-3.5 ms | 2.5-3.2 ms | 1.7-2.1 ms |
| Open and read every tag root | 0.6-0.7 ms | 3.2-3.5 ms | 46-50 ms | 48-53 ms |
| Peak memory, every root read | 5-7 MB | 5 MB | 36-39 MB | 38-41 MB |

The Xbox's memory is the file's own pages. They are clean and shared, and
the system takes them back when it needs to, instead of heap the process
holds. MCC's cost is all in inflating. Opening inflates 1.8-2.1 MB (the
index, the names and the string ids). A read inflates only the chunks it
touches; reading every tag of the map and of shared.map inflates about
24 MB.

## Next

The consumers. Each is its own piece, proven on replays:

- **Objects and weapons:** Halo 2's object, weapon and unit code from the
  decomp, reading tags through `h2_tag_get` and the block accessors.
- **Rukus shapes:** built at load from `phmo` (through its layout on MCC)
  and from the BSP's collision, which reads in place on both sets.
- **The renderer:** geometry and bitmaps read when drawn, as the original
  does. This needs the resource reader (MCC's textures.dat and its raw
  chunks) behind the same page reader.
- **Xbox rules in place:** the title update's values and #4372's MCC
  overrides written with `h2_tags_word_set` at open, not baked into a built
  level.
