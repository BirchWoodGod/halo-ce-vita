"""MCC maps past the native 1,024 squads or 256 platoons.

Some MCC maps have more squads or platoons than the
engine's arrays hold, and the engine cut the rest off, so scripts couldn't
find the late squads. Such a map now gets larger arrays right below the MCC
script threads in the game state's unused tail, and its checkpoints use
footer version 5, whose checksum also covers those arrays. Every other map
keeps the native arrays and footer version 4 (chester's fix, OpenCE
8966499338, e76e48daae, bfc8de645f).

mcc_checkpoint_prepare_encounters and the checksums are taken from
port/common/mcc/game/mcc_checkpoint.c and compiled with stand-ins; the engine's
use of the bounds is checked in source/ai/encounters.c and encounters.h."""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
CHECKPOINT = (ROOT / "port" / "common" / "mcc" / "game" / "mcc_checkpoint.c").read_text(encoding="latin-1")
FOOTER = (ROOT / "port" / "linux" / "game" / "mcc_checkpoint_footer.inl").read_text(encoding="latin-1")
ENCOUNTERS = (ROOT / "source" / "ai" / "encounters.c").read_text(encoding="latin-1")
ENCOUNTERS_H = (ROOT / "source" / "ai" / "encounters.h").read_text(encoding="latin-1")
CACHE = (ROOT / "port" / "common" / "mcc" / "game" / "mcc_cache.c").read_text(encoding="latin-1")
TAIL = (ROOT / "port" / "linux" / "include" / "game_state_tail.h").read_text(encoding="latin-1")


def function(source, signature):
    # (the definition: the last match, after any forward declaration)
    start = source.rindex(signature)
    return source[start:source.index("\n}\n", start) + 3]


PROGRAM = r"""
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define SHORT_MAX 32767
#define MAXIMUM_SQUADS_PER_MAP 1024
#define MAXIMUM_PLATOONS_PER_MAP 256
#define _error_silent 0
static void error(int kind, char const *format, ...) { (void)kind; (void)format; }
struct tag_block { long count; void *address; };
struct encounter_definition { char name[32]; struct tag_block squads, platoons; };
#define TAG_BLOCK_GET_ELEMENT(block, index, type) (&((type *)(block)->address)[index])
struct squad_datum { unsigned char bytes[52]; };
struct platoon_datum { unsigned char bytes[12]; };
struct encounter_limits { short squads; short platoons; };
static struct squad_datum native_squad_memory[1], *squad_array = native_squad_memory;
static struct platoon_datum native_platoon_memory[1], *platoon_array = native_platoon_memory;
static struct encounter_limits const *extended_encounter_limits;
static unsigned char arena[4 << 20];
static unsigned long arena_used = 1 << 20;
static unsigned char *game_state_port_cpu_region(unsigned long *used, unsigned long *capacity)
{ *used = arena_used; *capacity = sizeof(arena); return arena; }
static struct { unsigned char *original, *address; unsigned long bytes; } mcc_encounters;
static struct encounter_limits mcc_encounter_limits;
static struct squad_datum *native_squads;
static struct platoon_datum *native_platoons;
@TAIL@
@PUT@
@CHECKSUMS@
@PREPARE@
@PAYLOAD@
@UNPACK_GUARD@
static struct encounter_definition encounters[64];
static void layout(long count, long squads_each, long platoons_each)
{
	long i;
	for (i = 0; i < count; i++) { encounters[i].squads.count = squads_each; encounters[i].platoons.count = platoons_each; }
}
static void release(void)
{
	if (mcc_encounters.bytes) {
		squad_array = native_squads; platoon_array = native_platoons; extended_encounter_limits = NULL;
		memcpy(mcc_encounters.address, mcc_encounters.original, mcc_encounters.bytes);
		free(mcc_encounters.original);
	}
	memset(&mcc_encounters, 0, sizeof(mcc_encounters));
}
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(void)
{
	struct tag_block block = { 0, encounters };
	unsigned char *threads = arena + sizeof(arena) - 65536;
	unsigned char payload[64];
	uint32_t plain, wide;

	/* a stock-sized map: nothing moves */
	layout(block.count = 32, 32, 8);
	CHECK(mcc_checkpoint_prepare_encounters(&block, threads) == 1);
	CHECK(!mcc_encounters.bytes && squad_array == native_squad_memory && !extended_encounter_limits);
	/* 1,600 squads, 200 platoons: the squads move, right below the threads */
	layout(block.count = 50, 32, 4);
	memset(threads - 1600 * sizeof(struct squad_datum), 0x5A, 1600 * sizeof(struct squad_datum));
	CHECK(mcc_checkpoint_prepare_encounters(&block, threads) == 1);
	CHECK(mcc_encounters.bytes == 1600 * sizeof(struct squad_datum));
	CHECK((unsigned char *)squad_array == threads - mcc_encounters.bytes);
	CHECK(platoon_array == native_platoon_memory);
	CHECK(extended_encounter_limits && extended_encounter_limits->squads == 1600 &&
		extended_encounter_limits->platoons == MAXIMUM_PLATOONS_PER_MAP);
	/* a second map before the first is let go: refused */
	CHECK(mcc_checkpoint_prepare_encounters(&block, threads) == 0);
	/* the checksum covers the arrays: a squad's change changes it */
	memset(payload, 7, sizeof(payload));
	plain = mcc_checkpoint_checksum(payload, sizeof(payload));
	wide = mcc_checkpoint_payload_checksum(payload, sizeof(payload), mcc_encounters.address);
	CHECK(plain != wide);
	CHECK(mcc_checkpoint_payload_checksum(payload, sizeof(payload), NULL) == plain);
	squad_array[1500].bytes[0] ^= 1;
	CHECK(mcc_checkpoint_payload_checksum(payload, sizeof(payload), mcc_encounters.address) != wide);
	/* letting go puts the original bytes and arrays back */
	release();
	CHECK(squad_array == native_squad_memory && !extended_encounter_limits);
	CHECK(threads[-1] == 0x5A);
	/* both arrays past their limits */
	layout(block.count = 40, 40, 10);
	CHECK(mcc_checkpoint_prepare_encounters(&block, threads) == 1);
	CHECK(mcc_encounters.bytes == 1600 * sizeof(struct squad_datum) + 400 * sizeof(struct platoon_datum));
	CHECK((unsigned char *)platoon_array == mcc_encounters.address + 1600 * sizeof(struct squad_datum));
	CHECK(extended_encounter_limits->platoons == 400);
	release();
	/* room only in the tail's head (OpenSauce's and the nav points':
	game_state_tail.h): refused, nothing changed */
	arena_used = (unsigned long)(threads - arena) - 1600 * sizeof(struct squad_datum) -
		400 * sizeof(struct platoon_datum) - 1000;
	CHECK(mcc_checkpoint_prepare_encounters(&block, threads) == 0);
	CHECK(!mcc_encounters.bytes && squad_array == native_squad_memory && !extended_encounter_limits);
	/* no room between the used arena and the threads: refused, nothing changed */
	arena_used = (unsigned long)(threads - arena) - 1000;
	CHECK(mcc_checkpoint_prepare_encounters(&block, threads) == 0);
	CHECK(!mcc_encounters.bytes && squad_array == native_squad_memory && !extended_encounter_limits);
	/* footer version 5 reads as version 4's footer */
	CHECK(unpack_takes(4) && unpack_takes(5) && !unpack_takes(6));
	printf("ok\n");
	return 0;
}
"""


def program():
    unpack = function(FOOTER, "static unsigned long mcc_checkpoint_campaign_unpack(")
    # (only the version test matters here)
    guard = re.search(r"if \((version >= 3u && version <= MCC_CHECKPOINT_FOOTER_VERSION_ENCOUNTERS)\)", unpack)
    assert guard, "the snapshot's unpacking takes versions 3 to 5"
    unpack_guard = ("#define MCC_CHECKPOINT_FOOTER_VERSION_ENCOUNTERS " +
                    re.search(r"#define MCC_CHECKPOINT_FOOTER_VERSION_ENCOUNTERS (\d+)u", FOOTER).group(1) + "u\n"
                    "static int unpack_takes(uint32_t version) { return " + guard.group(1) + "; }")
    tail = TAIL[TAIL.index("enum\n{"):TAIL.index("#endif /* __GAME_STATE_TAIL_H */")]
    return (PROGRAM.replace("@TAIL@", tail).replace("@PUT@", function(CHECKPOINT, "static void mcc_checkpoint_put("))
            .replace("@CHECKSUMS@", function(CHECKPOINT, "static uint32_t mcc_checkpoint_checksum_continue(") +
                     function(CHECKPOINT, "static uint32_t mcc_checkpoint_checksum("))
            .replace("@PREPARE@", function(CHECKPOINT, "int mcc_checkpoint_prepare_encounters("))
            .replace("@PAYLOAD@", function(CHECKPOINT, "static uint32_t mcc_checkpoint_payload_checksum("))
            .replace("@UNPACK_GUARD@", unpack_guard))


def test_prepare_encounters(tmp_path):
    compiler = shutil.which("cc") or shutil.which("clang") or shutil.which("gcc")
    if not compiler:
        pytest.skip("no C compiler")
    source = tmp_path / "encounters.c"
    source.write_text(program(), encoding="utf-8")
    binary = tmp_path / "encounters"
    subprocess.run([compiler, "-std=c99", "-Wall", "-Werror", "-Wno-unused-function", str(source), "-o", str(binary)],
                   check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout


def test_versions():
    capture = function(CHECKPOINT, "int mcc_checkpoint_capture(")
    assert ("mcc_encounters.bytes ? MCC_CHECKPOINT_FOOTER_VERSION_ENCOUNTERS :\n        MCC_CHECKPOINT_FOOTER_VERSION"
            in capture)
    validate = function(CHECKPOINT, "int mcc_checkpoint_validate(")
    assert "version != MCC_CHECKPOINT_FOOTER_VERSION_ENCOUNTERS" in validate
    assert "else if (version < 1 || version > MCC_CHECKPOINT_FOOTER_VERSION) goto failed;" in validate
    assert "mcc_checkpoint_payload_checksum(tail, bytes, encounters)" in validate
    assert re.search(r"#define MCC_CHECKPOINT_FOOTER_VERSION 4u\n#define MCC_CHECKPOINT_FOOTER_VERSION_ENCOUNTERS 5u", FOOTER)
    dispose = function(CHECKPOINT, "void mcc_checkpoint_dispose(")
    assert "extended_encounter_limits = NULL;" in dispose and "squad_array = native_squads;" in dispose


def test_engine_uses_the_bounds():
    assert "struct encounter_limits const *extended_encounter_limits;" in ENCOUNTERS
    initialize = function(ENCOUNTERS, "void encounters_initialize_for_new_map(")
    assert initialize.count("extended_encounter_limits ?") == 2
    fit = function(ENCOUNTERS, "static void encounter_definition_fit(")
    assert fit.count("extended_encounter_limits ?") == 2
    assert ENCOUNTERS_H.count("extended_encounter_limits &&") == 2


def test_loader_prepares_after_the_threads():
    load = function(CACHE, "struct cache_file_tag_header *mcc_cache_tags_load(")
    threads = load.index("thread_storage = mcc_script_threads_prepare();")
    prepare = load.index("mcc_checkpoint_prepare_encounters(&scenario->ai_encounters, thread_storage)")
    assert threads < prepare < load.index("mcc_loaded = TRUE;")
