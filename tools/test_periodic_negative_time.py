"""A periodic function at a time before 0 (a material animated with a negative
period: the Custom Edition map Deathtrap's wet materials have -0.4) took its
fraction with fmod, which keeps the sign, and blended past the two table
samples it was between: values outside 0 to 1, an assert on the color in a
debug build (source/math/periodic_functions.c: periodic_function_evaluate).
Before 0 the sample is now the one below and the fraction what is left over
to it; from 0 on nothing changes, bit for bit. The Xbox's maps have negative
periods too (b30's sliding textures) and keep the Xbox's answers everywhere.

periodic_function_evaluate is taken from the game's source and compiled
with stand-ins and a table of its own."""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
PERIODIC = (ROOT / "source" / "math" / "periodic_functions.c").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


HARNESS = r"""
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
typedef float real;
typedef unsigned char byte;
typedef int boolean;
#define TRUE 1
#define FALSE 0
#define FLAG(bit) (1L << (bit))
#define TEST_FLAG(flags, bit) (((flags) & FLAG(bit)) != 0)
#define VALID_INDEX(index, count) ((index) >= 0 && (index) < (count))
#define match_assert(file, line, x) do { if (!(x)) { printf("assert %d\n", line); exit(1); } } while (0)
enum { _periodic_function_one = 0, _periodic_function_slide = 6, _periodic_function_slide_variable_period = 7,
	NUMBER_OF_PERIODIC_FUNCTIONS = 12 };
enum { PERIODIC_FUNCTION_TABLE_SIZE = 1024, PERIODIC_FUNCTION_TABLE_MASK = PERIODIC_FUNCTION_TABLE_SIZE - 1 };
enum { SLIDE_PERIODIC_FUNCTION_FLAGS = FLAG(_periodic_function_slide) | FLAG(_periodic_function_slide_variable_period) };
#define HALO_CUSTOM_EDITION
enum { MAP_KIND_XBOX = 1 << 0 };
static unsigned long map_kind_flags;
static boolean map_kind_is(unsigned long kinds) { return (map_kind_flags & kinds) != 0; }
static long fast_ftol(real value) { return (long)__builtin_rint((double)value); }
static void function_type_error(char const *kind, short type) { (void)kind; (void)type; }
static boolean function_tables_initialized = TRUE;
static byte tables[NUMBER_OF_PERIODIC_FUNCTIONS][PERIODIC_FUNCTION_TABLE_SIZE];
static byte *periodic_function_tables[NUMBER_OF_PERIODIC_FUNCTIONS];
@FUNCTION@
/* the function as it was, for times from 0 on */
static real before(short function_type, real time)
{
	long index;
	byte *table = periodic_function_tables[function_type];
	real fraction, first_value, second_value, result;

	if (function_type == _periodic_function_one)
		return 1.0f;
	time *= 25.6f;
	fraction = (real)fmod((double)time, 1.0);
	index = fast_ftol(time-fraction);
	index &= PERIODIC_FUNCTION_TABLE_MASK;
	first_value = table[index] * (1.0f/255.0f);
	index = (index+1)&PERIODIC_FUNCTION_TABLE_MASK;
	second_value = table[index] * (1.0f/255.0f);
	if (TEST_FLAG(SLIDE_PERIODIC_FUNCTION_FLAGS, function_type))
	{
		if (first_value > 0.75f && second_value < 0.25f)
			second_value += 1.0f;
		result = (1.0f-fraction)*first_value + second_value*fraction;
		return result > 1.0f ? result-1.0f : result;
	}
	return (1.0f-fraction)*first_value + second_value*fraction;
}
#define CHECK(x) do { if (!(x)) { printf("line %d: %s (type %d, time %.9g)\n", __LINE__, #x, type, (double)t); return 1; } } while (0)
int main(void)
{
	short type;
	long step;
	real t = 0;

	srand(7);
	for (type = 0; type < NUMBER_OF_PERIODIC_FUNCTIONS; type++)
	{
		int index;

		periodic_function_tables[type] = tables[type];
		for (index = 0; index < PERIODIC_FUNCTION_TABLE_SIZE; index++)
			tables[type][index] = type == _periodic_function_slide || type == _periodic_function_slide_variable_period ?
				(byte)(index * 255 / (PERIODIC_FUNCTION_TABLE_SIZE - 1)) : (byte)(rand() & 0xFF);
	}
	/* an Xbox map: as it was everywhere, before 0 too, bit for bit */
	map_kind_flags = MAP_KIND_XBOX;
	for (type = 0; type < NUMBER_OF_PERIODIC_FUNCTIONS; type++)
	{
		for (step = 0; step < 20000; step++)
		{
			t = step * 0.00731f;
			CHECK(periodic_function_evaluate(type, t) == before(type, t));
			t = -(step * 0.00731f) - 0.0001f;
			CHECK(periodic_function_evaluate(type, t) == before(type, t));
		}
	}
	/* any other map */
	map_kind_flags = 0;
	for (type = 0; type < NUMBER_OF_PERIODIC_FUNCTIONS; type++)
	{
		for (step = 0; step < 20000; step++)
		{
			real value;

			/* from 0 on: as it was, bit for bit */
			t = step * 0.00731f;
			CHECK(periodic_function_evaluate(type, t) == before(type, t));
			/* before 0: within 0 to 1, between the two samples either side,
			and a period (40) on the same as a period before */
			t = -(step * 0.00731f) - 0.0001f;
			value = periodic_function_evaluate(type, t);
			CHECK(value >= 0.0f && value <= 1.0f);
			if (type != _periodic_function_slide && type != _periodic_function_slide_variable_period)
			{
				real scaled = t * 25.6f;
				long below = (long)floor((double)scaled);
				real a = tables[type][below & PERIODIC_FUNCTION_TABLE_MASK] / 255.0f;
				real b = tables[type][(below + 1) & PERIODIC_FUNCTION_TABLE_MASK] / 255.0f;

				if (type != _periodic_function_one)
					CHECK(value >= fminf(a, b) - 1e-6f && value <= fmaxf(a, b) + 1e-6f);
			}
			CHECK(fabsf(value - periodic_function_evaluate(type, t + 40.0f)) < 0.02f);
		}
		/* exactly on a sample before 0: that sample */
		t = -1.0f / 25.6f * 3.0f;
		if (type != _periodic_function_one)
			CHECK(fabsf(periodic_function_evaluate(type, t) -
				tables[type][(PERIODIC_FUNCTION_TABLE_SIZE - 3)] / 255.0f) < 1e-4f);
	}
	printf("ok\n");
	return 0;
}
"""


def test_negative_time_stays_between_its_samples(tmp_path):
    cc = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
    if not cc:
        pytest.skip("no C compiler")
    source = tmp_path / "periodic.c"
    source.write_text(HARNESS.replace("@FUNCTION@", function(PERIODIC, "periodic_function_evaluate")))
    binary = tmp_path / "periodic"
    subprocess.run([cc, "-std=c99", "-O1", "-o", str(binary), str(source), "-lm"], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0 and result.stdout.strip() == "ok", result.stdout
