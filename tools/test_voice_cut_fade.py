"""A voice cut off by Flush (each weapon fires on its object's one channel, so
the plasma pistol's and rifle's rapid fire cut the last shot off at every
shot) dropped from wherever it was to silence: a click. It now fades out
over 5 ms, mixed at its gains when it is cut and played under what comes
next, and an earlier cut's fade still playing goes on under the new one
(port/linux/src/dsound_sdl.c: voice_cut_tail, voice_cut_tail_mix).

The two functions are taken from the mixer's source and run with a voice
that plays a full scale tone."""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
MIXER = (ROOT / "port" / "linux" / "src" / "dsound_sdl.c").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


HARNESS = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
typedef int BOOL;
#define TRUE 1
#define FALSE 0
#define MAXIMUM_OUTPUT_CHANNELS 8
@DEFINE@
static unsigned long output_channels = 2;
struct sdl_stream
{
	BOOL paused;
	unsigned long packet_count;
	BOOL gains_valid;
	double phase;
	float *cut_tail;
	unsigned long cut_tail_channels, cut_tail_left, cut_tail_read;
	unsigned long cut_tail_frames;
};
/* 0: the mixer's own fade (Halo 2 mode sets its own) */
static unsigned long dsound_sdl_cut_fade_frames;
/* a full scale 1 kHz tone, starting at its peak */
static void mix_voice(struct sdl_stream *stream, float *output, float *send, unsigned long frames)
{
	unsigned long frame, channel;

	for (frame = 0; frame < frames; frame++, stream->phase += 1.0)
	{
		float value = cosf(2.0f * 3.14159265f * 1000.0f * (float)stream->phase / 48000.0f);

		for (channel = 0; channel < output_channels; channel++)
			output[frame * output_channels + channel] += value;
		send[frame] += value * 0.5f;
	}
}
@FUNCTIONS@
#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(void)
{
	struct sdl_stream stream = { FALSE, 1, TRUE, 0.0, NULL, 0, 0, 0, 0 };
	float output[2 * 512], send[512], last = 1.0f, step, largest = 0.0f;
	unsigned long frame;
	/* the tone's own largest step from one frame to the next */
	float tone_step = 2.0f * sinf(3.14159265f * 1000.0f / 48000.0f);

	voice_cut_tail(&stream);
	CHECK(stream.cut_tail_left == CUT_FADE_FRAMES);
	memset(output, 0, sizeof(output));
	memset(send, 0, sizeof(send));
	/* played in two mixes */
	voice_cut_tail_mix(&stream, output, send, 100);
	voice_cut_tail_mix(&stream, output + 200, send + 100, 412);
	CHECK(stream.cut_tail_left == 0);
	for (frame = 0; frame < 512; frame++)
	{
		CHECK(isfinite(output[frame * 2]) && isfinite(send[frame]));
		step = fabsf(output[frame * 2] - last);
		if (step > largest)
			largest = step;
		last = output[frame * 2];
	}
	/* from the tone's peak (where it was cut) to silence with no step larger than the tone's own */
	CHECK(largest <= tone_step * 1.05f);
	/* silent after the fade */
	for (frame = CUT_FADE_FRAMES; frame < 512; frame++)
		CHECK(output[frame * 2] == 0.0f && send[frame] == 0.0f);
	/* a second cut part way through the first: the first's rest plays under it */
	stream.phase = 0.0;
	voice_cut_tail(&stream);
	memset(output, 0, sizeof(output));
	memset(send, 0, sizeof(send));
	voice_cut_tail_mix(&stream, output, send, 50);
	stream.phase = 0.0;
	voice_cut_tail(&stream);
	CHECK(stream.cut_tail_left == CUT_FADE_FRAMES);
	/* the new fade's first frame holds the new cut and the old fade's 51st */
	CHECK(stream.cut_tail[0] > 1.0f);
	/* a paused voice, or one never mixed, has nothing to fade */
	stream.cut_tail_left = 0;
	stream.paused = TRUE;
	voice_cut_tail(&stream);
	CHECK(stream.cut_tail_left == 0);
	stream.paused = FALSE;
	stream.gains_valid = FALSE;
	voice_cut_tail(&stream);
	CHECK(stream.cut_tail_left == 0);
	free(stream.cut_tail);
	printf("ok\n");
	return 0;
}
"""


def test_a_cut_voice_fades_out(tmp_path):
    cc = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
    if not cc:
        pytest.skip("no C compiler")
    define = "\n".join(re.search(r"^#define " + name + r" \d+$", MIXER, re.M).group(0)
                       for name in ("CUT_FADE_FRAMES", "CUT_FADE_MAXIMUM_FRAMES"))
    functions = function(MIXER, "cut_fade_frames") + function(MIXER, "voice_cut_tail") + \
        function(MIXER, "voice_cut_tail_mix")
    source = tmp_path / "cut.c"
    source.write_text(HARNESS.replace("@DEFINE@", define).replace("@FUNCTIONS@", functions))
    binary = tmp_path / "cut"
    subprocess.run([cc, "-std=c99", "-o", str(binary), str(source), "-lm"], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0 and result.stdout.strip() == "ok", result.stdout


def test_flush_fades_and_a_flush_inside_a_flush_goes_on():
    cut = function(MIXER, "stream_cut")
    assert cut.index("if (stream->flushing)") < cut.index("stream->flushing = TRUE;") < \
        cut.index("voice_cut_tail(stream);") < cut.index("stream_complete_head(")
    assert "stream_cut(stream_from_interface(object), TRUE);" in function(MIXER, "stream_flush")
    assert "stream_cut(stream, FALSE);" in function(MIXER, "stream_release")
    assert "mix_stream(stream, output, reverb.send, frames);" in function(MIXER, "mix")


FLUSHING = r"""
#include <stdio.h>
typedef int BOOL;
#define TRUE 1
#define FALSE 0
struct sdl_stream
{
	BOOL flushing;
};
/* what the stream would play: its next packet, at full gain */
static void mix_voice(struct sdl_stream *stream, float *output, float *send, unsigned long frames)
{
	unsigned long frame;

	(void)stream;
	for (frame = 0; frame < frames; frame++)
	{
		output[frame] += 1.0f;
		send[frame] += 1.0f;
	}
}
/* the fade of what was cut */
static void voice_cut_tail_mix(struct sdl_stream *stream, float *output, float *send, unsigned long frames)
{
	unsigned long frame;

	(void)stream;
	for (frame = 0; frame < frames; frame++)
	{
		output[frame] += 0.25f;
		send[frame] += 0.125f;
	}
}
/* (the mix a stream's voice goes through: the same one, where a console does not mix its steady blocks apart) */
#define mix_voice_play mix_voice
@FUNCTIONS@
#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(void)
{
	struct sdl_stream stream = { FALSE };
	float output[256] = { 0 }, send[256] = { 0 };

	/* playing: the voice and any fade under it */
	mix_stream(&stream, output, send, 256);
	CHECK(output[0] == 1.25f && output[255] == 1.25f && send[0] == 1.125f);
	/* being flushed (the game's callback has the lock's turn): the fade
	alone, none of the packet next in line */
	stream.flushing = TRUE;
	mix_stream(&stream, output, send, 256);
	CHECK(output[0] == 1.5f && output[255] == 1.5f && send[0] == 1.25f);
	/* flushed: it plays what it is given next */
	stream.flushing = FALSE;
	mix_stream(&stream, output, send, 256);
	CHECK(output[0] == 2.75f && send[255] == 2.375f);
	printf("ok\n");
	return 0;
}
"""


def test_a_stream_being_flushed_plays_only_the_fade(tmp_path):
    """Flush gives the packets back one at a time and lets the mixer's lock
    go around the game's callback for each: a mix in between played up to a
    chunk of the next packet at full gain over the fade"""
    cc = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
    if not cc:
        pytest.skip("no C compiler")
    source = tmp_path / "flushing.c"
    source.write_text(FLUSHING.replace("@FUNCTIONS@", function(MIXER, "mix_stream")))
    binary = tmp_path / "flushing"
    subprocess.run([cc, "-std=c99", "-Wall", "-Werror", "-o", str(binary), str(source)], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0 and result.stdout.strip() == "ok", result.stdout
    # (the flag is up for the whole of the flush, callbacks included)
    cut = function(MIXER, "stream_cut")
    assert cut.index("stream->flushing = TRUE;") < cut.index("stream_complete_head(") < cut.index("stream->flushing = FALSE;")
