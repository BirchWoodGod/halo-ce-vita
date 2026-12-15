"""The signed legacy table's room and its layout aliases (issue #2796).

The game reads a table document of up to 64 KB (DELTA_LEGACY_DOCUMENT_SIZE),
and a row's layout may name another of its versions instead of a fact
("46": "44"): delta.c's json_layouts takes that version's fact. Builds before
this one read 16 KB and no alias, so tools/delta_table.py still publishes
16 KB at most, and an alias only in the rows of wires that read them
(ALIAS_WIRE).

The C half builds port/linux/src/delta.c alone, as the delta_table fuzz
target does. Needs a C compiler for that half; no game assets.
"""

import json
import shutil
import subprocess
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))

import delta_table  # noqa: E402

PROGRAM = r"""
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void platform_log(const char *format, ...);
const char *platform_save_root(void);

#include "port/linux/src/delta.c"

void platform_log(const char *format, ...) { (void)format; }
const char *platform_save_root(void) { return "."; }
const char *config_string(const char *name) { (void)name; return ""; }
void config_folder(char *path, size_t size) { if (size) path[0] = 0; }
char *config_file_read(const char *path, size_t *size) { (void)path; (void)size; return NULL; }
void network_rules_set_layout_source(int (*source)(struct delta_layout_fact *facts, int count)) { (void)source; }

static int failures;

#define CHECK(condition, text) do { if (!(condition)) { printf("FAIL: %s\n", text); failures++; } } while (0)

static int parse(const char *text, struct delta_table *table)
{
	const char *why = NULL;

	return delta_table_parse(text, strlen(text), table, &why);
}

static char *row_table(const char *layouts)
{
	static char text[4096];

	snprintf(text, sizeof(text), "{\"delta_legacy\":1,\"serial\":2,\"wires\":{\"" DELTA_WIRE "\":"
		"{\"announce\":44,\"minimum\":11,\"maximum\":47,\"layouts\":%s}}}", layouts);
	return text;
}

static struct delta_layout_fact const *fact_of(struct delta_table const *table, int version)
{
	int index;

	for (index = 0; index < table->layout_count; index++)
		if (table->layouts[index].version == version)
			return &table->layouts[index];
	return NULL;
}

int main(void)
{
	struct delta_table table;
	struct delta_layout_fact const *a, *b;
	char *big;
	size_t size, at;

	CHECK(DELTA_LEGACY_DOCUMENT_SIZE == 65536, "the document's room is 64 KB");
	CHECK(parse(row_table("{\"45\":{\"settings_size\":13200,\"options_size\":44},\"46\":\"45\"}"), &table),
		"an alias is taken");
	a = fact_of(&table, 45);
	b = fact_of(&table, 46);
	CHECK(table.layout_count == 2 && a && b && b->settings_size == 13200 && b->options_size == 44 &&
		b->version == 46 && a->version == 45, "the alias is its version's copy of the fact it names");
	CHECK(parse(row_table("{\"46\":\"45\",\"45\":{\"settings_size\":13200}}"), &table) &&
		fact_of(&table, 46) && fact_of(&table, 46)->settings_size == 13200, "an alias before its fact");
	CHECK(!parse(row_table("{\"46\":\"44\"}"), &table), "an alias of a version the row lacks");
	CHECK(!parse(row_table("{\"45\":{\"settings_size\":13200},\"46\":\"45\",\"47\":\"46\"}"), &table),
		"an alias of an alias");
	CHECK(!parse(row_table("{\"46\":\"46\"}"), &table), "an alias of itself");
	CHECK(!parse(row_table("{\"46\":\"x\"}"), &table), "an alias that names no version");
	CHECK(parse(row_table("{\"45\":{\"settings_size\":13200}}"), &table), "a plain fact as before");

	/* (a document past 16 KB: another wire's rows, padded) */
	size = 40000;
	big = malloc(size + 1);
	at = (size_t)snprintf(big, size, "{\"delta_legacy\":1,\"serial\":2,\"wires\":{\"" DELTA_WIRE "\":"
		"{\"announce\":44,\"minimum\":11,\"maximum\":47},\"chupa-99z\":{\"announce\":1,\"minimum\":1,\"maximum\":1,"
		"\"pad\":\"");
	while (at < size - 8)
		big[at++] = 'x';
	memcpy(big + at, "\"}}}", 5);
	CHECK(delta_table_parse(big, strlen(big), &table, &(const char *){ NULL }), "a 40 KB document is read");
	free(big);
	size = DELTA_LEGACY_DOCUMENT_SIZE + 1;
	big = malloc(size + 1);
	memset(big, ' ', size);
	big[0] = '{';
	big[size - 1] = '}';
	big[size] = 0;
	CHECK(!delta_table_parse(big, size, &table, &(const char *){ NULL }), "a document past 64 KB is not");
	free(big);
	printf("%d failures\n", failures);
	return failures != 0;
}
"""


def test_game_reads_aliases_and_64_kb(tmp_path):
    cc = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
    if not cc:
        pytest.skip("no C compiler")
    source = tmp_path / "table_alias.c"
    source.write_text(PROGRAM)
    binary = tmp_path / "table_alias"
    built = subprocess.run([cc, "-std=gnu11", "-w", "-D__HALO_LINUX_PLATFORM_H", "-include", "pthread.h",
                            "-I", str(ROOT), "-iquote", str(ROOT / "port/linux/include"), "-iquote", str(ROOT / "port/linux/src"),
                            "-I", str(ROOT / "port/third_party/monocypher"), str(source),
                            str(ROOT / "port/third_party/monocypher/monocypher.c"),
                            str(ROOT / "port/third_party/monocypher/monocypher-ed25519.c"),
                            "-lpthread", "-o", str(binary)], capture_output=True, text=True)
    assert built.returncode == 0, built.stderr[-3000:]
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout


FACT = {"settings_size": 13200, "options_size": 44}


def table(wire, layouts):
    return {"delta_legacy": 1, "serial": 2,
            "wires": {wire: {"announce": 44, "minimum": 11, "maximum": 47, "layouts": layouts}}}


def test_tool_takes_an_alias_only_in_a_wire_that_reads_it():
    newer = json.dumps(table("chupa-45b", {"45": FACT, "46": "45"})).encode()
    delta_table.parse(newer)
    older = json.dumps(table("chupa-45a", {"45": FACT, "46": "45"})).encode()
    with pytest.raises(delta_table.TableError, match="alias"):
        delta_table.parse(older)
    for bad in ({"46": "44"}, {"45": FACT, "46": "45", "47": "46"}, {"46": "46"}):
        with pytest.raises(delta_table.TableError):
            delta_table.parse(json.dumps(table("chupa-45b", bad)).encode())


def test_tool_writes_aliases_and_reads_them_back():
    layouts = {"44": dict(FACT), "45": dict(FACT), "46": dict(FACT), "47": {"settings_size": 13300}}
    aliased = delta_table.alias_layouts(layouts)
    assert aliased == {"44": FACT, "45": "44", "46": "44", "47": {"settings_size": 13300}}
    assert delta_table.resolve_aliases("chupa-45b", aliased) == layouts


def test_tool_publishes_16_kb_at_most():
    assert delta_table.PUBLISH_SIZE == 16384
    padded = table("chupa-45a", {"45": FACT})
    padded["wires"]["chupa-99z"] = {"announce": 1, "minimum": 1, "maximum": 1, "follows": "build-1"}
    document = json.dumps(padded).encode()
    document = document[:-1] + b" " * (16385 - len(document)) + b"}"
    with pytest.raises(delta_table.TableError, match="more than 16384"):
        delta_table.parse(document)
