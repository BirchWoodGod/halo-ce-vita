"""The big-endian consoles' tag swap tables
(port/console/game/tag_byte_swap_tables.c) are made by
tools/tag_swap_generate.py from the game's structures and the code that reads
them. A regeneration has to give the committed tables back unless the game
itself changed.

A console's release-style build reads tags and tag blocks inline in its
busiest units (tag_groups.h's tag_get_fast and tag_block_get_element_fast).
The generator only knew the calls, so in such a build it missed what those
units read: a light was read as the structure with its two unused pairs at
+0x2C and +0xA4 only in object_lights.c, one of those units, and a
regeneration there would have stopped swapping them (#4080).

The first test runs the generator's reader over code that reads a tag and a
block both ways (the host's clang, its AST). The second regenerates the
tables where a console's build is configured, TAG_SWAP_BUILD naming it (the
Xbox 360's, with this game as its submodule) and TAG_SWAP_MAPS the Xbox's
retail maps, and compares them with the committed ones byte for byte."""
import importlib.util
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
TABLES = ROOT / "port/console/game/tag_byte_swap_tables.c"


def generator():
    spec = importlib.util.spec_from_file_location("tag_swap_generate", ROOT / "tools/tag_swap_generate.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


# a tag and a block read as the calls do, and as the inline forms do
SOURCE = r"""
typedef unsigned long size_t;
struct tag_block { long count; void *address; void *definition; };
struct light_view { long flags; float radius; };
struct light_element { short a; short b; };
struct light_holder { long x; struct tag_block elements; };
void *tag_get(long group_tag, long tag_index);
void *tag_block_get_element_with_size(struct tag_block const *block, long index, size_t size);
static __inline__ void *tag_get_fast(long group_tag, long tag_index) { return (tag_get)(group_tag, tag_index); }
static __inline__ void *tag_block_get_element_fast(struct tag_block const *block, long index, size_t size)
{
	return tag_block_get_element_with_size(block, index, size);
}
enum { LIGHT_TAG = 0x6C696768 };
#ifdef INLINE
#define tag_get(group_tag, tag_index) tag_get_fast((group_tag), (tag_index))
#define ELEMENT(block, index, type) ((type *)tag_block_get_element_fast((block), (index), sizeof(type)))
#else
#define ELEMENT(block, index, type) ((type *)tag_block_get_element_with_size((block), (index), sizeof(type)))
#endif
float light_radius(long index)
{
	struct light_view *light = (struct light_view *)tag_get(LIGHT_TAG, index);
	return light->radius;
}
short holder_element(struct light_holder *holder, long index)
{
	struct light_element *element = ELEMENT(&holder->elements, index, struct light_element);
	return element->a;
}
"""


def reads(tmp_path: Path, clang: str, inline: bool):
    module = generator()
    source = tmp_path / "reads.c"
    source.write_text(SOURCE)
    command = [clang, "-fsyntax-only", "-Xclang", "-ast-dump=json", "-Wno-everything", str(source)]
    if inline:
        command.insert(1, "-DINLINE")
    tree = json.loads(subprocess.run(command, check=True, capture_output=True, text=True).stdout)
    elements, roots, calls = {}, {}, {}
    module.ENUM_VALUES.clear()
    module.collect_enum_values(tree)
    module.collect_ast(tree, elements, roots, calls)
    return roots, elements


def test_the_inline_accessors_are_read_like_the_calls(tmp_path):
    clang = shutil.which("clang")
    if not clang:
        pytest.skip("no clang")
    roots, elements = reads(tmp_path, clang, inline=False)
    assert roots == {0x6C696768: {"struct light_view"}}
    assert elements.get(("member", "struct light_holder", "elements")) == {"struct light_element"}
    assert reads(tmp_path, clang, inline=True) == (roots, elements)


def test_regenerating_gives_the_committed_tables(tmp_path):
    build = os.environ.get("TAG_SWAP_BUILD")
    maps = os.environ.get("TAG_SWAP_MAPS")
    if not build or not maps:
        pytest.skip("TAG_SWAP_BUILD (a configured console build) and TAG_SWAP_MAPS (the retail maps) not set")
    output = tmp_path / "tag_byte_swap_tables.c"
    result = subprocess.run([sys.executable, str(ROOT / "tools/tag_swap_generate.py"), "--build", build,
                             "--maps", maps, "--output", str(output)], capture_output=True, text=True)
    assert result.returncode == 0, result.stderr[-4000:]
    if output.read_bytes() != TABLES.read_bytes():
        import difflib
        diff = difflib.unified_diff(TABLES.read_text().splitlines(), output.read_text().splitlines(),
                                    "committed", "regenerated", lineterm="", n=1)
        pytest.fail("a regeneration changes the committed tables:\n" + "\n".join(list(diff)[:80]))
