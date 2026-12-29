#!/usr/bin/env python3
"""The Halo 3 level make gives the same bytes every run, on every machine
(#4383; port/linux/game/halo2/h3_level.c and h3_make_portable.h).

Without maps (CI): h3_make_portable.h, which every unit of the make
includes, is compiled into a harness and run twice on a fixture, the heap
filled with other junk each time:
- its sort keeps items that compare equal in the order given (qsort's
  order of equals is each C library's own: Apple's, glibc's and musl's
  differ), and both runs give the same bytes;
- its float functions are the double ones rounded to float once, the same
  values Python's math gives rounded the same way;
- the units of the make include it.

With a build and maps, the make itself is run (a dedicated server alone,
one null client so that its game starts: tools/h2_loopback_match.py),
each time in fresh folders, and its output - the header, the tags and the
virtual file, HALO_H3_MAKE_HASH=2 and HALO_H3_MAKE_DUMP - must hash the
same every time:

    python3 tools/test_h3_make_stable.py --binary build/linux64/chupathingy \\
        --h3-maps ~/halo-maps/maps_halo3_mcc --set mcc --map guardian --runs 2
    python3 tools/test_h3_make_stable.py --binary B --h3-maps ~/halo-maps/maps_halo3_xbox360 --set xbox360 \\
        --map chill --runs 3 --work /tmp/h3stable --keep

Under pytest that check is skipped unless HALO_H3_MAKE_BINARY and
HALO_H3_MAKE_MAPS (and HALO_H3_MAKE_SET, mcc by default) name a build and a
maps folder (HALO_H3_MAKE_MAP: the map, guardian by default). The maps are
read in place, nothing is fetched, and each copy has its own folders. On
Linux the second run's heap is filled with junk (MALLOC_PERTURB_), so a
byte the make never set shows. On a Mac one copy runs at a time (the
system link port is fixed there)."""
import argparse
import hashlib
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import math
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
HALO2 = ROOT / "port/linux/game/halo2"
HEADER = HALO2 / "h3_make_portable.h"
# (the units whose code makes a level's tags and virtual file)
MAKE_UNITS = ["h3_level.c", "h3_sandbox.c", "h3_characters.c", "h3_fx_tags.c"]

HARNESS = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "h3_make_portable.h"

struct item
{
	unsigned char key;
	unsigned long id;
	unsigned char pad[11];
};

static int item_compare(void const *a, void const *b)
{
	return (int)((struct item const *)a)->key - (int)((struct item const *)b)->key;
}

static int int_compare(void const *a, void const *b)
{
	return *(int const *)a - *(int const *)b;
}

int main(int argc, char **argv)
{
	int junk = argc > 1 ? atoi(argv[1]) : 0;
	enum { COUNT = 5000 };
	struct item *items;
	unsigned long seed = 12345, i;
	static float const inputs[] = { -3.0f, -1.0f, -0.5f, -1e-3f, 0.0f, 1e-7f, 0.25f, 0.5f, 0.7f, 1.0f, 1.5f,
		2.0f, 3.14159265f, 7.5f, 20.0f };
	int n = (int)(sizeof(inputs) / sizeof(inputs[0])), k;
	int small[3] = { 3, 1, 2 };

	/* (the heap filled with this run's junk, then given back: memory
	the sort takes may come back with it) */
	{
		unsigned char *fill = malloc(1 << 20);

		memset(fill, junk, 1 << 20);
		free(fill);
	}
	items = malloc(sizeof(*items) * COUNT);
	memset(items, junk, sizeof(*items) * COUNT);
	for (i = 0; i < COUNT; i++)
	{
		seed = seed * 1103515245UL + 12345UL;
		items[i].key = (unsigned char)((seed >> 16) % 7);
		items[i].id = i;
	}
	qsort(items, COUNT, sizeof(*items), item_compare);
	for (i = 0; i < COUNT; i++)
		printf("sort %u %lu\n", items[i].key, items[i].id);
	qsort(small, 3, sizeof(int), int_compare);
	printf("small %d %d %d\n", small[0], small[1], small[2]);
	for (k = 0; k < n; k++)
	{
		float x = inputs[k];
		float v[12];
		int j;

		v[0] = sinf(x), v[1] = cosf(x), v[2] = atan2f(x, -1.0f), v[3] = atan2f(-0.0f, x), v[4] = expf(x), v[5] = powf(1.7f, x);
		v[6] = x > 0.0f ? logf(x) : 0.0f, v[7] = x >= -1.0f && x <= 1.0f ? asinf(x) : 0.0f;
		v[8] = x >= -1.0f && x <= 1.0f ? acosf(x) : 0.0f, v[9] = tanf(x), v[10] = exp2f(x), v[11] = x > 0.0f ? log2f(x) : 0.0f;
		printf("math %d", k);
		for (j = 0; j < 12; j++)
		{
			unsigned int bits;

			memcpy(&bits, &v[j], 4);
			printf(" %08x", bits);
		}
		printf("\n");
	}
	free(items);
	return 0;
}
"""

INPUTS = [-3.0, -1.0, -0.5, -1e-3, 0.0, 1e-7, 0.25, 0.5, 0.7, 1.0, 1.5, 2.0, 3.14159265, 7.5, 20.0]


def f32(x):
    return struct.unpack("<f", struct.pack("<f", x))[0]


def bits(x):
    return f"{struct.unpack('<I', struct.pack('<f', x))[0]:08x}"


def expected_math():
    lines = []
    for k, value in enumerate(INPUTS):
        x = f32(value)
        values = [math.sin(x), math.cos(x), math.atan2(x, -1.0), math.atan2(-0.0, x), math.exp(x), math.pow(f32(1.7), x),
                  math.log(x) if x > 0 else 0.0, math.asin(x) if -1 <= x <= 1 else 0.0, math.acos(x) if -1 <= x <= 1 else 0.0,
                  math.tan(x), 2.0 ** x, math.log2(x) if x > 0 else 0.0]
        lines.append(f"math {k} " + " ".join(bits(v) for v in values))
    return lines


def expected_sort():
    seed, items = 12345, []
    for i in range(5000):
        seed = (seed * 1103515245 + 12345) & 0xFFFFFFFFFFFFFFFF
        items.append(((seed >> 16) % 7, i))
    # (a stable sort: equals in the order given)
    return [f"sort {key} {i}" for key, i in sorted(items, key=lambda item: item[0])]


@pytest.fixture(scope="module")
def harness(tmp_path_factory):
    cc = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
    if not cc:
        pytest.skip("no C compiler")
    directory = tmp_path_factory.mktemp("h3_make_stable")
    (directory / "harness.c").write_text(HARNESS)
    out = directory / "harness"
    subprocess.run([cc, "-std=gnu89", "-O2", "-ffp-contract=off", "-w", "-I", str(HALO2), str(directory / "harness.c"),
                    "-o", str(out), "-lm"], check=True)
    return out


def harness_run(binary, junk):
    result = subprocess.run([str(binary), str(junk)], capture_output=True, text=True, timeout=60)
    assert result.returncode == 0, result.stderr
    return result.stdout.splitlines()


def test_the_sort_keeps_equals_in_order(harness):
    lines = harness_run(harness, 0)
    assert [line for line in lines if line.startswith("sort ")] == expected_sort()
    assert "small 1 2 3" in lines


def test_two_runs_give_the_same_bytes(harness):
    assert harness_run(harness, 0x00) == harness_run(harness, 0xA5)


def test_the_float_functions_round_once_from_double(harness):
    got = [line for line in harness_run(harness, 0) if line.startswith("math ")]
    assert got == expected_math()


@pytest.mark.parametrize("unit", MAKE_UNITS)
def test_the_make_units_include_it(unit):
    assert '#include "h3_make_portable.h"' in (HALO2 / unit).read_text(errors="replace"), f"{unit} does not include h3_make_portable.h"


# ---------- the make itself (a build and maps)

def sha256(path):
    digest = hashlib.sha256()
    with open(path, "rb") as file:
        for chunk in iter(lambda: file.read(1 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest()


def make_once(binary, h3_maps, halo_maps, set_name, map_name, work, junk, port_base, address):
    """one make in fresh folders under work: (header, tags, virtual file) hashes, or raises"""
    if work.exists():
        shutil.rmtree(work)
    work.mkdir(parents=True)
    command = [sys.executable, str(ROOT / "tools/h2_loopback_match.py"), "--title", "3", "--game", str(binary),
               "--h3-maps", str(h3_maps), "--halo-maps", str(halo_maps), "--map", map_name, "--gametype", "slayer",
               "--clients", "1", "--null-clients", "--seconds", "600", "--server-start", "8", "--port-base", str(port_base),
               "--work", str(work), "--env", f"HALO_FILES_SET={set_name}", "--env", "HALO_H2_LOAD_GAP_MS=0",
               "--server-env", "HALO_H3_MAKE_HASH=2", "--server-env", "HALO_H3_MAKE_DUMP=."]
    if address:
        command += ["--server-address", address]
    if junk:
        command += ["--server-env", f"MALLOC_PERTURB_={junk}"]
    log = work / "server" / "out.log"
    with open(work / "run.out", "w") as out:
        process = subprocess.Popen(command, cwd=str(ROOT), stdout=out, stderr=subprocess.STDOUT)
        line = None
        try:
            for _ in range(900):
                if process.poll() is not None:
                    break
                if log.exists():
                    found = re.search(r"the make's output: (header [0-9a-f]+), tags ([0-9a-f]+)", log.read_text(errors="replace"))
                    if found:
                        line = found.group(0)
                        break
                time.sleep(1)
        finally:
            process.terminate()
            try:
                process.wait(timeout=30)
            except subprocess.TimeoutExpired:
                process.kill()
    if not line:
        raise RuntimeError(f"no make's output in {log}")
    data = work / "server" / "data"
    for _ in range(30):
        if (data / f"{map_name}.file").exists() and (data / f"{map_name}.tags").exists():
            break
        time.sleep(1)
    header = re.search(r"header ([0-9a-f]+)", line).group(1)
    return header, sha256(data / f"{map_name}.tags"), sha256(data / f"{map_name}.file")


def make_runs(binary, h3_maps, halo_maps, set_name, map_name, runs, work, keep=False):
    results = []
    linux = sys.platform.startswith("linux")
    for run in range(runs):
        folder = work / f"run-{run + 1}"
        results.append(make_once(binary, h3_maps, halo_maps, set_name, map_name, folder, 165 if linux and run % 2 else 0,
                                 29100 + 200 * run, f"127.0.0.{71 + run}" if linux else None))
        print(f"{set_name} {map_name} run {run + 1}: header {results[-1][0]}, tags {results[-1][1]}, virtual file {results[-1][2]}")
        if not keep:
            for name in (f"{map_name}.tags", f"{map_name}.file"):
                (folder / "server" / "data" / name).unlink(missing_ok=True)
    return results


def test_the_make_twice_is_the_same(tmp_path):
    binary = os.environ.get("HALO_H3_MAKE_BINARY")
    maps = os.environ.get("HALO_H3_MAKE_MAPS")
    if not binary or not maps:
        pytest.skip("no build or maps (HALO_H3_MAKE_BINARY, HALO_H3_MAKE_MAPS)")
    halo_maps = os.environ.get("HALO_H3_MAKE_HALO_MAPS") or str(Path.home() / "halo-maps/maps")
    results = make_runs(Path(binary), Path(maps), Path(halo_maps), os.environ.get("HALO_H3_MAKE_SET", "mcc"),
                        os.environ.get("HALO_H3_MAKE_MAP", "guardian"), 2, tmp_path)
    assert results[0] == results[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--binary", required=True)
    parser.add_argument("--h3-maps", required=True, help="the Halo 3 maps folder (read in place)")
    parser.add_argument("--halo-maps", default=str(Path.home() / "halo-maps/maps"), help="Halo's own maps (the kit's)")
    parser.add_argument("--set", default="mcc", choices=["mcc", "xbox360"])
    parser.add_argument("--map", default="guardian")
    parser.add_argument("--runs", type=int, default=2)
    parser.add_argument("--work", help="the folders' root (default: a temporary folder, removed after)")
    parser.add_argument("--keep", action="store_true", help="keep the made tags and virtual files")
    args = parser.parse_args()
    work = Path(args.work).resolve() if args.work else Path(tempfile.mkdtemp(prefix="h3_make_stable-"))
    try:
        results = make_runs(Path(args.binary).resolve(), Path(args.h3_maps), Path(args.halo_maps), args.set, args.map, args.runs, work,
                            args.keep)
    finally:
        if not args.work:
            shutil.rmtree(work, ignore_errors=True)
    same = all(result == results[0] for result in results)
    print("the same every run" if same else "DIFFERS")
    return 0 if same else 1


if __name__ == "__main__":
    sys.exit(main())
