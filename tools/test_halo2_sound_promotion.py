"""Halo 2 mode: a sound's promotion (how often it may start, in stages).

promotion_check is taken from port/linux/game/halo2/h2_sound.c and compiled
with the stages Zanzibar's MCC files give the small rocks (stage 0: pitch
range 2, count 10, threshold 2895, increment 297; stage 1: range 0, count 10,
threshold 5820, increment 597; stage 2: range 1, no count, 2 s). The hooks'
places in sound_manager.c are read from the source."""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SOUND = (ROOT / "port" / "linux" / "game" / "halo2" / "h2_sound.c").read_text(encoding="utf-8")
GESTALT_H = (ROOT / "port" / "linux" / "game" / "halo2" / "h2_gestalt.h").read_text(encoding="utf-8")
MANAGER = (ROOT / "source" / "sound" / "sound_manager.c").read_text(encoding="utf-8")


def block(source, start):
    at = source.index(start)
    return source[at:source.index("\n};\n", at) + 4]


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


HARNESS = r"""
#include <stdio.h>
#include <string.h>
typedef int boolean;
#define TRUE 1
#define FALSE 0
#define NONE -1
enum { H2_SOUND_PROMOTION_STAGES = 8 };
@STRUCTS@
@FUNCTIONS@
static struct promotion_state rocks;
static void stage(int k, short range, short count, float duration, long threshold, long increment)
{
	rocks.definition.stages[k].pitch_range = range;
	rocks.definition.stages[k].count = count;
	rocks.definition.stages[k].duration = duration;
	rocks.definition.stages[k].threshold = threshold;
	rocks.definition.stages[k].increment = increment;
}
int main(void)
{
	long now, i;
	boolean held;

	rocks.definition.stage_count = 3;
	stage(0, 2, 10, 0.f, 2895, 297);
	stage(1, 0, 10, 0.f, 5820, 597);
	stage(2, 1, 0, 2.f, 0, 1150);
	rocks.active_stage = NONE;
	/* one rock a second: always the first stage */
	for (now = 1000; now <= 20000; now += 1000)
		printf("slow %ld %d\n", promotion_check(&rocks, now, &held), held);
	/* a shower, one every 15 ms for 6 s: the later stages, and the last holds */
	for (now = 30000, i = 0; i < 400; i++, now += 15)
		printf("shower %ld %d\n", promotion_check(&rocks, now, &held), held);
	/* a second after it: back to the first */
	printf("after %ld %d\n", promotion_check(&rocks, now + 3000, &held), held);
	return 0;
}
"""


@pytest.fixture(scope="module")
def runs(tmp_path_factory):
    compiler = shutil.which("cc") or shutil.which("clang") or shutil.which("gcc")
    if not compiler:
        pytest.skip("no C compiler")
    structs = block(GESTALT_H, "struct h2_snd_promotion_stage") + block(GESTALT_H, "struct h2_snd_promotion\n") + \
        block(SOUND, "struct promotion_state")
    source = HARNESS.replace("@STRUCTS@", structs).replace("@FUNCTIONS@", function(SOUND, "promotion_check"))
    folder = tmp_path_factory.mktemp("promotion")
    (folder / "t.c").write_text(source, encoding="utf-8")
    subprocess.run([compiler, "-std=c99", "-o", str(folder / "t"), str(folder / "t.c")], check=True)
    out = subprocess.run([str(folder / "t")], check=True, capture_output=True, text=True).stdout.split("\n")
    return [line.split() for line in out if line]


def test_a_sound_played_now_and_then_stays_in_its_first_stage(runs):
    assert [r[1:] for r in runs if r[0] == "slow"] == [["0", "0"]] * 20


def test_a_shower_moves_through_the_stages_and_the_last_holds(runs):
    shower = [(int(r[1]), int(r[2])) for r in runs if r[0] == "shower"]
    stages = [s for s, _ in shower]
    assert 1 in stages and 2 in stages
    # every tenth or so start passes the first stage while the shower lasts
    assert stages[:9] == [0] * 9
    # while the last stage's 2 s hold, a start that reaches no later stage is held back
    first_two = stages.index(2)
    assert any(held for s, held in shower[first_two + 1:first_two + 100])
    assert not any(held for s, held in shower[:first_two])


def test_the_hold_ends(runs):
    after = [r for r in runs if r[0] == "after"][0]
    assert after[1:] == ["0", "0"]


def test_the_sound_manager_asks_only_on_a_halo2_level():
    assert "h2_sound_promotion_start(definition_index" in MANAGER
    assert "h2_sound_promotion_superseded(sound->definition_index" in MANAGER
    assert "h2_sound_promotion_has(sound->definition_index)" in MANAGER
    # each in a HALO2() hook, and h2_sound.c answers nothing without a Halo 2 level's sounds
    for name in ("h2_sound_promotion_start(definition_index", "h2_sound_promotion_superseded(sound->definition_index"):
        line = next(l for l in MANAGER.splitlines() if name in l)
        assert "HALO2({" in line
    assert "if (!h2_sound_globals.loaded || definition_index == NONE)" in function(SOUND, "promotion_get")


def test_off_switch():
    assert 'setting("HALO_H2_SOUND_PROMOTION", 1)' in SOUND
