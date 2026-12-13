"""A looping sound fading out of range crashed: each refresh copied its
owner's whole source into the loop's, and the owner never sets the source's
obstruction and occlusion (game_sound.c's is on its stack; they are worked
out only for a sound heard, in range: source_audible). The loop's sounds
took whatever they held into their gains. The loop now keeps its own, 0 for
a new loop (source/sound/sound_manager.c: sound_refresh_looping)."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SOUND = (ROOT / "source" / "sound" / "sound_manager.c").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


def test_a_loop_keeps_its_own_obstruction_and_occlusion():
    body = function(SOUND, "sound_refresh_looping")
    copy = body.index("loop->source = *source;")
    before, after = body[:copy], body[copy:copy + 200]
    assert "real obstruction = new_looping_sound ? 0.0f : loop->source.obstruction;" in before
    assert "real occlusion = new_looping_sound ? 0.0f : loop->source.occlusion;" in before
    assert "loop->source.obstruction = obstruction;" in after
    assert "loop->source.occlusion = occlusion;" in after
    # the whole source is copied only there
    assert body.count("loop->source = *source;") == 1
