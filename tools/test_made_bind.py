"""A made level's bind (port/linux/game/halo2/made_bind.c): tables kept as data and put back.

made_bind.c is compiled into a small harness twice, as a 64-bit and (where the compiler can) a 32-bit program - the
PC's and the Vita's layouts of the same structures: a long, a pointer and a wide character differ in size, a lock is
skipped, a nested structure holds a pointer -, and the two must write the same bytes and each read the other's.
Reading is all or none: a record of another layout or name leaves every table as it was. A layout whose fields leave
a hole in the structure is refused."""
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
HALO2 = ROOT / "port" / "linux" / "game" / "halo2"

HARNESS = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "made_bind.h"

void platform_log(const char *format, ...) { (void)format; }

struct item { long tag; void *link; float weight; };
static struct
{
	char name[10];
	long count;
	struct item items[3];
	int lock[3];                /* (a lock: not kept) */
	wchar_t text[4];
	double scale;
	struct item *extra;
	short tail;
} table;
typedef __typeof__(table) table_type;

static struct made_bind_field const item_fields[] = {
	MADE_BIND_FIELD(struct item, tag, MADE_BIND_LONG),
	MADE_BIND_FIELD(struct item, link, MADE_BIND_POINTER),
	MADE_BIND_FIELD(struct item, weight, MADE_BIND_BYTES),
};
static struct made_bind_layout const item_layout = MADE_BIND_LAYOUT(struct item, item_fields);
static struct made_bind_field const table_fields[] = {
	MADE_BIND_FIELD(table_type, name, MADE_BIND_BYTES),
	MADE_BIND_FIELD(table_type, count, MADE_BIND_LONG),
	MADE_BIND_NESTED(table_type, items, item_layout),
	MADE_BIND_FIELD(table_type, lock, MADE_BIND_SKIP),
	MADE_BIND_FIELD(table_type, text, MADE_BIND_WCHAR),
	MADE_BIND_FIELD(table_type, scale, MADE_BIND_BYTES),
	MADE_BIND_FIELD(table_type, extra, MADE_BIND_POINTER),
	MADE_BIND_FIELD(table_type, tail, MADE_BIND_BYTES),
};
static struct made_bind_layout const table_layout = MADE_BIND_LAYOUT(table_type, table_fields);
/* (a hole: count left out) */
static struct made_bind_field const holed_fields[] = {
	MADE_BIND_FIELD(table_type, name, MADE_BIND_BYTES),
	MADE_BIND_NESTED(table_type, items, item_layout),
};
static struct made_bind_layout const holed_layout = MADE_BIND_LAYOUT(table_type, holed_fields);
static int plain_count;  /* (plain: an int - the engine's longs are 4 bytes on every build of its files, lp64_rewrite.py; not this harness's) */

static void bind_all(struct made_bind *bind)
{
	table_type *t = made_bind_table(bind, "table", &table, &table_layout, 1);

	if (t)
		made_bind_heap(bind, "table.extra", (void **)&t->extra, &item_layout, 2, malloc, free);
	MADE_BIND_PLAIN(bind, plain_count);
}

static void show(void)
{
	printf("name %s count %ld", table.name, (long)table.count);
	for (int k = 0; k < 3; k++)
		printf(" item %ld %d %.2f", (long)table.items[k].tag, table.items[k].link != NULL, table.items[k].weight);
	printf(" lock %d %d %d text %ls scale %.3f", table.lock[0], table.lock[1], table.lock[2], table.text, table.scale);
	if (table.extra)
		printf(" extra %ld %.2f %ld", (long)table.extra[0].tag, table.extra[0].weight, (long)table.extra[1].tag);
	else
		printf(" extra none");
	printf(" tail %d plain %d\n", table.tail, plain_count);
}

int main(int argc, char **argv)
{
	if (!strcmp(argv[1], "write"))
	{
		struct made_bind *bind = made_bind_begin_write();
		unsigned long size;
		unsigned char const *data;
		FILE *file;

		strcpy(table.name, "guardian");
		table.count = -3;
		for (int k = 0; k < 3; k++)
			table.items[k].tag = 100 + k, table.items[k].link = &table, table.items[k].weight = 0.5f * k;
		table.lock[0] = 7;
		wcscpy(table.text, L"abc");
		table.scale = 1.25;
		table.extra = calloc(2, sizeof(struct item));
		table.extra[0].tag = -1, table.extra[0].weight = 2.5f, table.extra[1].tag = 42;
		table.tail = 9;
		plain_count = 77;
		bind_all(bind);
		data = made_bind_data(bind, &size);
		if (!data)
			return 2;
		file = fopen(argv[2], "wb");
		fwrite(data, 1, size, file);
		fclose(file);
		made_bind_end(bind);
		return 0;
	}
	if (!strcmp(argv[1], "read") || !strcmp(argv[1], "damaged"))
	{
		static unsigned char data[65536];
		FILE *file = fopen(argv[2], "rb");
		unsigned long size = (unsigned long)fread(data, 1, sizeof(data), file);
		struct made_bind *bind;
		int committed;

		fclose(file);
		/* (the load's own values: kept where the bind is refused, the lock always) */
		strcpy(table.name, "before");
		table.lock[0] = 1, table.lock[1] = 2, table.lock[2] = 3;
		plain_count = 5;
		if (!strcmp(argv[1], "damaged"))
			data[2 + 1] ^= 0x20;        /* (the first record's name) */
		bind = made_bind_begin_read(data, size);
		bind_all(bind);
		committed = made_bind_commit(bind);
		printf("%s %s\n", committed ? "committed" : "refused", made_bind_why(bind));
		made_bind_end(bind);
		show();
		return 0;
	}
	if (!strcmp(argv[1], "holed"))
	{
		printf("%d %d\n", made_bind_layout_check(&table_layout), made_bind_layout_check(&holed_layout));
		return 0;
	}
	return 1;
}
"""


def build(work, bits):
    compiler = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    binary = work / f"bind{bits}"
    result = subprocess.run([compiler, f"-m{bits}", "-std=gnu11", "-Wall", "-Werror", "-Wno-unused-function", "-I", str(HALO2), "-o", str(binary),
                             str(work / "harness.c"), str(HALO2 / "made_bind.c")], capture_output=True, text=True)
    return binary if result.returncode == 0 else None


def run(binary, *arguments):
    return subprocess.run([str(binary), *map(str, arguments)], capture_output=True, text=True, check=True).stdout


def harnesses(work):
    (work / "harness.c").write_text(HARNESS)
    built = {bits: build(work, bits) for bits in (64, 32)}
    assert built[64], "the 64-bit harness does not compile"
    return built


def test_round_trip_and_both_layouts(tmp_path):
    built = harnesses(tmp_path)
    run(built[64], "write", tmp_path / "w64")
    out = run(built[64], "read", tmp_path / "w64")
    assert out.startswith("committed")
    assert "name guardian count -3 item 100 0 0.00 item 101 0 0.50 item 102 0 1.00" in out
    assert "lock 1 2 3 text abc scale 1.250 extra -1 2.50 42 tail 9 plain 77" in out
    if built[32]:
        run(built[32], "write", tmp_path / "w32")
        assert (tmp_path / "w32").read_bytes() == (tmp_path / "w64").read_bytes()
        assert run(built[32], "read", tmp_path / "w64") == out


def test_all_or_none(tmp_path):
    built = harnesses(tmp_path)
    run(built[64], "write", tmp_path / "w")
    out = run(built[64], "damaged", tmp_path / "w")
    assert out.startswith("refused")
    assert "name before" in out and "lock 1 2 3" in out and "plain 5" in out and "extra none" in out


def test_layout_holes(tmp_path):
    built = harnesses(tmp_path)
    assert run(built[64], "holed").split() == ["1", "0"]


if __name__ == "__main__":
    import tempfile
    for test in (test_round_trip_and_both_layouts, test_all_or_none, test_layout_holes):
        with tempfile.TemporaryDirectory(dir=sys.argv[1] if len(sys.argv) > 1 else None) as folder:
            test(Path(folder))
            print(test.__name__, "passed")
