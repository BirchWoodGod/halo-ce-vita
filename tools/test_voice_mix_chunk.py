"""mix_voice (port/linux/src/dsound_sdl.c) gathers a voice's mono signal for
the HRTF in hrtf_mono, a buffer of one mix chunk (MIX_CHUNK_FRAMES). The
HRTF's share was zero for a longer mix, but a voice whose rendering was
still fading out was gathered all the same, past the buffer's end.

The source is read: the buffer's size, the one place it is written, and
the condition that place is under."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MIXER = (ROOT / "port/linux/src/dsound_sdl.c").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^(?:static )?[a-zA-Z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


def test_the_mono_signal_is_gathered_only_in_a_mix_the_buffer_holds():
    body = function(MIXER, "mix_voice")
    assert "float hrtf_mono[MIX_CHUNK_FRAMES];" in body
    # (written in one place, a frame at a time, only when binaural)
    writes = re.findall(r"^(\t+)(.*hrtf_mono\[[^\]]*\]\s*=.*)$", body, re.M)
    assert len(writes) == 1 and "hrtf_mono[frame] =" in writes[0][1]
    before = body[:body.index(writes[0][1])].rstrip().splitlines()[-1].strip()
    assert before == "if (binaural)"
    # (binaural is set once, and never for a mix longer than the buffer)
    sets = re.findall(r"^\tbinaural = ([^;]*);", body, re.M | re.S)
    assert len(sets) == 1
    assert re.sub(r"\s+", " ", sets[0]).startswith("frames <= MIX_CHUNK_FRAMES && (")
    # (and frame never passes frames in the loop that writes it)
    assert "for (frame = 0; frame < frames; frame++)" in body
