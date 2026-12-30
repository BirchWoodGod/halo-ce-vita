"""MCC model strips that end with a face whose vertices are all missing.

Some MCC maps (Biscuit's Island Assault) have a model part whose strip ends
with a separate run of triangles naming vertices past the part's count. The
converter keeps the strip through its last complete triangle when the join
repeats both end indices and the missing vertices run on from the count;
any other index past the count still refuses the part.

mg_missing_strip_vertices and mg_model_strip are taken from
port/common/mcc/game/mcc_geometry.c and compiled with a stand-in for error().
The index cases are chester's (OpenCE 36486b477c)."""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
GEOMETRY = (ROOT / "port" / "common" / "mcc" / "game" / "mcc_geometry.c").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^static int " + name + r"\(", source, re.M)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


PROGRAM = r"""
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#define _error_silent 0
static int logged_omitted;
static void error(int kind, char const *format, ...) { (void)kind; if (format[14] == 'o') logged_omitted = 1; }
@FUNCTIONS@
int main(int argc, char **argv)
{
	uint32_t count = (uint32_t)atoi(argv[1]), triangles = (uint32_t)(argc - 5);
	unsigned short indices[64];
	int i, ok;

	for (i = 3; i < argc; i++)
		indices[i - 3] = (unsigned short)atoi(argv[i]);
	ok = mg_model_strip(indices, count, &triangles);
	printf("%d %u %d\n", ok, ok ? triangles : 0u, logged_omitted);
	return 0;
}
"""


@pytest.fixture(scope="module")
def strip_tool(tmp_path_factory):
    compiler = shutil.which("cc") or shutil.which("clang") or shutil.which("gcc")
    if not compiler:
        pytest.skip("no C compiler")
    folder = tmp_path_factory.mktemp("strip")
    source = folder / "strip.c"
    code = function(GEOMETRY, "mg_missing_strip_vertices") + function(GEOMETRY, "mg_model_strip")
    source.write_text(PROGRAM.replace("@FUNCTIONS@", code), encoding="utf-8")
    binary = folder / "strip"
    subprocess.run([compiler, "-std=c99", "-Wall", "-Werror", "-Wno-unused-function", str(source), "-o", str(binary)],
                   check=True)
    return binary


def run(tool, count, indices):
    # (argv[2] is a placeholder: the strip is argv[3] on, its triangles argc - 5)
    output = subprocess.run([str(tool), str(count), "-"] + [str(i) for i in indices],
                            capture_output=True, text=True, check=True).stdout.split()
    return int(output[0]), int(output[1]), int(output[2])


PANELS = [0, 1, 2, 3, 3, 4, 4, 5, 6, 7, 7, 8, 8, 9, 10, 11, 11, 12, 12, 13, 14, 15]


def test_missing_last_face_is_trimmed(strip_tool):
    # 12 vertices: the last face (12..15) is dropped, 16 indices kept
    ok, triangles, omitted = run(strip_tool, 12, PANELS)
    assert ok and triangles == 16 - 2 and omitted


def test_complete_strip_is_kept(strip_tool):
    ok, triangles, omitted = run(strip_tool, 16, PANELS)
    assert ok and triangles == len(PANELS) - 2 and not omitted


def test_single_remaining_triangle(strip_tool):
    ok, triangles, _ = run(strip_tool, 3, [2, 0, 1, 1, 3, 3, 4, 5])
    assert ok and triangles == 1


@pytest.mark.parametrize("indices", [
    [0, 1, 2, 0, 3, 3, 4, 5],        # no repeated last vertex
    [0, 1, 2, 2, 3, 4, 5],           # no repeated first vertex
    [0, 1, 2, 2, 3, 3, 4],           # incomplete triangle
    [0, 1, 2, 2, 3, 3, 4, 5, 0],     # valid vertex after the break
    [0, 1, 2, 2, 3, 3, 4, 7],        # gap in missing vertices
    [0, 1, 2, 2, 4, 4, 5, 6],        # missing strip starts beyond the next vertex
    [0, 1, 1, 1, 3, 3, 4, 5],        # no drawable triangle remains
])
def test_ambiguous_strip_is_refused(strip_tool, indices):
    ok, _, _ = run(strip_tool, 3, indices)
    assert not ok


def test_none_is_not_a_missing_vertex(strip_tool):
    ok, _, _ = run(strip_tool, 65533, [0, 1, 2, 2, 65533, 65533, 65534, 65535])
    assert not ok


def test_part_uses_the_trimmed_strip():
    """mg_part trims before the tangents and sizes the index buffer from the
    trimmed strip"""
    part = GEOMETRY[GEOMETRY.index("static int mg_part("):]
    trim = part.index("mg_model_strip(indices,count,&triangles)")
    assert trim < part.index("mg_model_tangents(vertices,count,indices,triangles)")
    assert trim < part.index("index_bytes=(triangles+2)*2;\n    for")


def test_unload_skips_unseated_riders():
    units = (ROOT / "source" / "units" / "units.c").read_text(encoding="latin-1")
    unload = units[units.index("short vehicle_scripting_unload("):]
    unload = unload[:unload.index("\n}\n")]
    assert "parent_object_index==vehicle_index && unit->unit.parent_seat_index!=NONE" in unload
