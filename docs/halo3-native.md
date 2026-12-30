# Halo 3: the native tag core

Today a Halo 3 level is made again at every load. `h3_level.c` reads the
player's map and builds a Halo CE cache file in memory, because the engine's
objects, renderer and collision read CE tags. On a server that takes 17-24 s
and peaks well over a gigabyte. Halo 3's own engine does none of this. It
reads the tag section into place, a tag is a pointer, and resources page in
when needed.

The plan is one codebase. Each title's engine code reads its own maps its
own way, on shared services. Code is shared where it can be and per title
where it must be, the way Stubbs mode is. Issue #4373 has the steps. This
page covers the first one (N1): the tags, read where they lie.

N1 changes no gameplay. The make keeps running and makes the same level,
byte for byte. What changes is how it reads the map: from the file's own
pages, not through copies.

## What N1 provides

- **The tag section in place.** `h3_cache_open` maps an MCC map's tag
  section (cache version 13) read-only from the file. Nothing is copied or
  converted. The pages are the system's file cache, shared and given back
  under pressure. A 360 map (version 11) has a different layout, so it is
  translated once at open into MCC's layout (`h3_x360.c`, as before), and
  that buffer is the section. MCC's layout is the one layout in memory.
  Linux, macOS, Android and the servers map. Windows does not yet: the
  game's units there see the port's own Win32 stand-ins, so its mapping
  comes with the platform layer in N2. Until then Windows reads as before.
- **The cache's reads from it.** `h3_cache_at` gives the bytes where they
  lie, not a copy in a scratch buffer. `h3_cache_read` and `h3_cache_read32`
  read from the section. Every reader of the make goes through these calls,
  so all of them now read in place. `HALO_H3_MAPPED_TAGS=0` reads MCC's maps
  through the old 64 KB blocks, to compare the two.
- **A tag table.** Each tag has its groups (its own and its two parents', as
  the file's group table holds them), its salt and its definition.
  `native_tag_get` is Halo 3's `tag_get`: a pointer. `native_tag_try_get`
  checks the datum's salt and the group, parents included, like the
  engine's `tag_try_and_get`.
- **Halo 3's fields in place.** `h3_tag_block`, `h3_tag_block_element`,
  `h3_tag_data` and `h3_tag_reference` take a field's address in the
  section and give pointers back. Each one is checked against the section.
  The file is anyone's.
- **Name keys for the network.** `native_tag_key` hashes a tag's group and
  its lower-cased name with FNV-1a. It is the same key that Halo 2's
  `h2_tag_map.c` (#4372) uses, so both titles share one scheme. A second
  tag with the same group and name is keyed again with `#n`.
  `native_tag_find_key` turns a key back into this map's tag. Two machines
  that hold the same tags then agree by name, not by index (#4362, #4368).
- **The make's output hash.** `HALO_H3_MAKE_HASH=1` logs a hash of the made
  level's header, one of its tags and one of the whole virtual file. `2` adds
  one line per range of the virtual file. `HALO_H3_MAKE_DUMP=<folder>` writes
  the tags and the virtual file out, under the data folder. With these, two
  builds or the two read paths can be compared byte for byte. The make
  already differs a little from run to run (#4383): 69 of Guardian's 89,324
  pages, the same ones each time. So a compare checks that two builds differ
  only where two runs of one build do.

## Shared and per title

| Part | Where | Shared? |
|---|---|---|
| A file range mapped read-only (mmap; a read into memory where there is no mapping) | `port/common/native/game/native_tags.c` | every title |
| The tag instance table: groups and parents, salt, definition; `tag_get`, `tag_try_and_get`, the iterator, names | `native_tags.c` | every title |
| A stored pointer turned into an offset: `(pointer << shift) - virtual_base` | `native_tags.c`; each title gives its rule | every title, with a per-title rule |
| Name keys | `native_tags.c` | Halo 2 and Halo 3 |
| The header, the sections, the string ids, the names, the 360 translation | `port/linux/game/halo2/h3_cache.c`, `h3_x360.c` | Halo 3 |
| Tag blocks (12 bytes), references (16), data (20) | `port/linux/game/halo3/h3_tags.c` | Halo 3 |
| The resource pages (zone and play tags, raw deflate, access points) | `h3_cache.c` | Halo 3 for now; the reader is the part N2 makes shared |

Halo 3's pointer rule for MCC is the address over four less the section's
virtual base. A 360 map's translation uses the same rule with a base of 0.
Halo 2's rule and its block layout are its own (#4376).

Nothing here is in the Xbox address space, and no 32-bit field points to
it. The table is the C library's memory. The section is the file's pages.

## Where it comes from

The engine's own versions are in Aaron Summers' Halo 3 decomp
(summers-aaron, commit f0728e3): `include/tag_files/tag_groups.h`
(`tag_get`, `tag_block_get_element_with_size`, `tag_data_get_pointer`),
`include/tag_files/tag_types.h` (`s_tag_block`, `s_tag_reference`,
`s_tag_data`, `cache_file_tag_instance`, `cache_file_tag_group`) and
`tu/blamlibxbox/cache_files.cpp` (`tag_instance_try_and_get`,
`tag_try_and_get_unsafe`, `tag_iterator_next`, and `scenario_tags_load`,
which reads the tag section into a fixed window with no fixup). The code
here follows them, with bounds checks added and the definition held as an
offset into the mapped section.

## Tests

`tools/test_h3_native_tags.py` builds the units the way the 64-bit builds
do and checks:

- the name keys against Halo 2's;
- a made-up table: salts, parents, and blocks that point outside;
- with `HALO_H3_MCC_MAPS` and `HALO_H3_X360_MAPS` set to map folders: each
  test map's table against the cache's own index, tag by tag; every weapon
  an item and an object by its parents; the weapon placements read through
  the pointer views against the make's reader; every byte of an MCC map's
  section the same in place and through the blocks; and the 360's and MCC's
  weapon placements the same.

## What N2 and N3 build on it

- **N2, resource paging.** Collision, animation, geometry and bitmaps are
  resources. Their controls sit in the zone tag and their data in the play
  tag's pages. N2 pages them in one at a time, with the control's fixups
  applied and an LRU over the pages, on the same mapped files. The page
  reader in `h3_cache.c` (raw deflate with access points every megabyte)
  moves to `port/common/native/` beside the table, so that Halo 2's MCC
  pages can use it too.
- **N3, the server's simulation on native tags.** Halo 3's object, weapon,
  unit, projectile and damage code (the decomp's game code) reads its tags
  with `native_tag_get` and the `h3_tag_*` views, not the CE tags the make
  builds. It is proven one piece at a time on replays. The network names
  tags by `native_tag_key`. When N3 replaces the make's consumers, the
  make is no longer needed on a server.

## Surface order on large maps with one cluster

Koi Swamp (#4544) puts the whole level in one cluster. The desktop build
holds 1,045,483 surfaces for this map. A view can draw 131,072. Sorting
along the longest axis spent that allowance at one end of the map. The
missing floor exposed the glowing jade statue before it rose.

When a single cluster exceeds the view limit, the level builder now ranks
groups of 1,024 consecutive surfaces by the mean area of their bounding
boxes. Broad surfaces such as the floor come first. Keeping neighbors
together reduces the number of separate draws. Menus and levels with
multiple clusters keep their existing order. The limits still apply, so
smaller details can be missing.

To check the floor, start local split-screen Slayer on Koi Swamp. Run
`@goto 8.5 44 0.35 260 -12` and look just right of the first player's
reticle. The ground should cover the statue. Leave all materials enabled.
