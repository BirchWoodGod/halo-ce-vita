"""A dedicated server's kept levels (port/linux/game/halo2/h2_level_keep.c):
a Halo 2 or Halo 3 server makes each level once and keeps it, in memory and
in <data>/level-keep. A kept level is used again only when its key is the
same: the map's files, the builders' versions, the game's own build and the
makers' settings. Anything else, and the level is made again. A damaged or
cut-short record is never used.

These build the record code alone (H2_LEVEL_KEEP_RECORD_ONLY) with the
game's SHA-256 and run it."""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
GAME = ROOT / "port" / "linux" / "game"
KEEP = GAME / "halo2" / "h2_level_keep.c"
MODE = GAME / "halo2_mode.c"

HARNESS = r"""
#include "h2_level_keep.c"

static struct h2_level_keep_inputs base(void)
{
	struct h2_level_keep_inputs in;
	int i;

	memset(&in, 0, sizeof(in));
	in.game = 3;
	strcpy(in.name, "guardian");
	in.room = 0x0C000000;
	in.link = 0x80000000ULL;
	in.word_count = 4;
	for (i = 0; i < 4; i++)
		in.words[i] = 10 + i;
	in.file_count = 2;
	strcpy(in.file_names[0], "guardian.map");
	strcpy(in.file_names[1], "shared.map");
	for (i = 0; i < 32; i++)
	{
		in.files[0][i] = (unsigned char)i;
		in.files[1][i] = (unsigned char)(i * 3);
		in.kit[i] = (unsigned char)(i * 5);
		in.build[i] = (unsigned char)(i * 7);
		in.settings[i] = (unsigned char)(i * 11);
	}
	return in;
}

static int same(struct h2_level_keep_inputs const *a, struct h2_level_keep_inputs const *b)
{
	unsigned char x[32], y[32];

	h2_level_keep_key(a, x);
	h2_level_keep_key(b, y);
	return !memcmp(x, y, 32);
}

int main(void)
{
	struct h2_level_keep_inputs a = base(), b;
	struct h2_level_keep_writer w;
	struct h2_level_keep_reader r;
	unsigned char key[32], other[32], *copy;
	unsigned long long size, n;
	char tags[1000];
	void const *found;
	int changed = 0, i;

	/* the same inputs: the same key */
	b = base();
	printf("same %d\n", same(&a, &b));
	/* each input changed: another key */
#define CHANGE(what) b = base(); what; changed += !same(&a, &b); printf("changed %s %d\n", #what, !same(&a, &b));
	CHANGE(b.game = 2)
	CHANGE(strcpy(b.name, "chill"))
	CHANGE(b.room += 4096)
	CHANGE(b.link += 4096)
	CHANGE(b.words[0]++)
	CHANGE(b.words[3]++)
	CHANGE(b.word_count = 3)
	CHANGE(b.files[0][31] ^= 1)
	CHANGE(b.files[1][0] ^= 1)
	CHANGE(strcpy(b.file_names[1], "single_player_shared.map"))
	CHANGE(b.file_count = 1)
	CHANGE(b.kit[5] ^= 1)
	CHANGE(b.build[0] ^= 1)
	CHANGE(b.settings[9] ^= 1)
	printf("changes %d\n", changed);

	/* a record written, read back, and damaged */
	h2_level_keep_key(&a, key);
	b = base();
	b.words[0]++;
	h2_level_keep_key(&b, other);
	for (i = 0; i < (int)sizeof(tags); i++)
		tags[i] = (char)(i * 13);
	memset(&w, 0, sizeof(w));
	if (!writer_begin(&w) || !h2_level_keep_part(&w, H2_LEVEL_KEEP_PART('t','a','g','s'), tags, sizeof(tags)) ||
		!h2_level_keep_part(&w, H2_LEVEL_KEEP_PART('d','i','r','h'), "abc", 3) || !writer_end(&w, key))
	{
		printf("write failed\n");
		return 1;
	}
	printf("whole %d\n", h2_level_keep_record_check(w.bytes, w.size, key));
	printf("other key %d\n", h2_level_keep_record_check(w.bytes, w.size, other));
	r.bytes = w.bytes;
	r.size = w.size;
	found = h2_level_keep_part_find(&r, H2_LEVEL_KEEP_PART('t','a','g','s'), &n);
	printf("tags back %d\n", found && n == sizeof(tags) && !memcmp(found, tags, sizeof(tags)));
	found = h2_level_keep_part_find(&r, H2_LEVEL_KEEP_PART('d','i','r','h'), &n);
	printf("dirh back %d\n", found && n == 3 && !memcmp(found, "abc", 3));
	found = h2_level_keep_part_find(&r, H2_LEVEL_KEEP_PART('n','o','n','e'), &n);
	printf("none back %d\n", found != NULL);
	/* cut short anywhere: refused */
	{
		int refused = 1;

		for (size = 0; size < w.size; size++)
			if (h2_level_keep_record_check(w.bytes, size, key))
				refused = 0;
		printf("cut refused %d\n", refused);
	}
	/* any byte changed: refused */
	{
		int refused = 1;

		copy = (unsigned char *)malloc((size_t)w.size);
		for (size = 0; size < w.size; size++)
		{
			memcpy(copy, w.bytes, (size_t)w.size);
			copy[size] ^= 0x40;
			if (h2_level_keep_record_check(copy, w.size, key))
				refused = 0;
		}
		printf("damage refused %d\n", refused);
		free(copy);
	}
	free(w.bytes);
	return 0;
}
"""


@pytest.fixture(scope="module")
def results(tmp_path_factory):
    compiler = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not compiler:
        pytest.skip("no C compiler")
    work = tmp_path_factory.mktemp("level_keep")
    (work / "harness.c").write_text(HARNESS)
    binary = work / "harness"
    subprocess.run([compiler, "-std=gnu11", "-w", "-DH2_LEVEL_KEEP_RECORD_ONLY", "-I", str(GAME / "halo2"),
                    "-I", str(GAME), "-o", str(binary), str(work / "harness.c"),
                    str(ROOT / "port" / "common" / "content" / "game" / "content_sha256.c")], check=True)
    out = subprocess.run([str(binary)], capture_output=True, text=True, check=True).stdout
    return dict(line.rsplit(" ", 1) for line in out.splitlines())


def test_the_same_inputs_give_the_same_key(results):
    assert results["same"] == "1"


def test_any_input_changed_gives_another_key(results):
    changes = {k: v for k, v in results.items() if k.startswith("changed ")}
    assert len(changes) == 14
    assert all(v == "1" for v in changes.values()), changes
    assert results["changes"] == "14"


def test_a_record_reads_back_whole(results):
    assert results["whole"] == "1"
    assert results["tags back"] == "1" and results["dirh back"] == "1" and results["none back"] == "0"


def test_another_key_damage_or_a_cut_is_refused(results):
    assert results["other key"] == "0"
    assert results["cut refused"] == "1"
    assert results["damage refused"] == "1"


def test_the_key_has_every_builder_version_and_the_build():
    text = KEEP.read_text()
    assert "/proc/self/exe" in text
    for word in ("shared.map", "single_player_shared.map", "h2kit.pack"):
        assert word in text or word in (GAME / "halo2" / "h2_level.c").read_text()
    h2 = (GAME / "halo2" / "h2_level.c").read_text()
    inputs = h2[h2.index("int h2_level_direct_keep_inputs("):]
    inputs = inputs[:inputs.index("\n}\n")]
    for word in ("H2_LEVEL_BUILDER_VERSION", "H2_WEAPONS_BUILDER_VERSION", "H2_OBJANIM_BUILDER_VERSION",
                 "h2_effects_signature", "h2_lighting_build_key", "h2_caps_level_word"):
        assert word in inputs, word
    h3 = (GAME / "halo2" / "h3_level.c").read_text()
    inputs = h3[h3.index("int h3_level_direct_keep_inputs("):]
    inputs = inputs[:inputs.index("\n}\n")]
    for word in ("H3_LEVEL_MAKE_VERSION", "H3_CACHE_VERSION", "h2_lighting_build_key"):
        assert word in inputs, word


def test_only_a_server_keeps_and_the_make_is_skipped_only_when_kept():
    text = KEEP.read_text()
    on = text[text.index("int h2_level_keep_on(void)"):]
    on = on[:on.index("\n}\n")]
    assert "h2_map_source_headless()" in on
    mode = MODE.read_text()
    assert "kept = h2_level_keep_take(" in mode
    assert "made = kept ||" in mode
    assert "if (made && !kept)" in mode and "h2_level_keep_put(" in mode


def test_a_record_is_written_whole_or_not_at_all():
    text = KEEP.read_text()
    write = text[text.index("static int disk_write("):]
    write = write[:write.index("\n}\n")]
    assert ".part" in write and "rename(" in write and "fsync(" in write
