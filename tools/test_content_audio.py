"""The content converters' shared audio pieces (port/common/content/game/content_audio.c):
the Xbox ADPCM block encoder, read back by the mixer's decoder beside it, and
the windowed-sinc rate converter MCC's Halo 1 sounds and Halo 2 mode's share.

content_audio.c is compiled alone with a small driver and run on made-up
signals (no game file):

- a block's first sample is in its header as it is, and a tone comes back
  from the decoder within a few dB of what IMA ADPCM can do, with no delay;
- the converter keeps a tone below the new Nyquist at its level, and takes
  one above it (which a linear converter folds back as a whistle) out;
- at the same rate it passes the frames through untouched."""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
GAME = ROOT / "port" / "linux" / "game"

DRIVER = r"""
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "content_audio.h"

#define FRAMES (64 * 400)
static short input[FRAMES * 2], decoded[FRAMES * 2], output[FRAMES * 2];
static unsigned char blocks[FRAMES / 64 * 72];

static void tone(double hz, double rate, int channels)
{
	int i, c;
	for (i = 0; i < FRAMES; i++)
		for (c = 0; c < channels; c++)
			input[i * channels + c] = (short)lrint(12000.0 * sin(2.0 * 3.14159265358979 * hz * i / rate + c));
}

/* the level (dB, against a full 12000 tone) of a channel */
static double level(const short *frames, int count, int channels, int channel)
{
	double sum = 0;
	int i;
	for (i = count / 4; i < count * 3 / 4; i++)
		sum += (double)frames[i * channels + channel] * frames[i * channels + channel];
	return 10.0 * log10(sum / (count / 2) / (12000.0 * 12000.0 / 2.0) + 1e-12);
}

int main(void)
{
	int channels, b, i, steps[2];
	for (channels = 1; channels <= 2; channels++)
	{
		double signal = 0, error = 0;
		int exact = 1;
		tone(440.0, 22050.0, channels);
		steps[0] = steps[1] = 0;
		for (b = 0; b < FRAMES / 64; b++)
		{
			unsigned char *block = blocks + b * 36 * channels;
			int c;
			content_xbox_adpcm_encode(input + b * 64 * channels, channels, channels, steps, block);
			for (c = 0; c < channels; c++)
			{
				content_xbox_adpcm_decode(block, channels, c, decoded + b * 64 * channels + c, channels);
				exact &= decoded[b * 64 * channels + c] == input[b * 64 * channels + c];
			}
		}
		for (i = 64 * channels; i < FRAMES * channels; i++)
		{
			signal += (double)input[i] * input[i];
			error += ((double)input[i] - decoded[i]) * ((double)input[i] - decoded[i]);
		}
		printf("adpcm %d %d %.1f\n", channels, exact, 10.0 * log10(signal / error));
	}
	{
		struct content_resample resample;
		size_t floats = content_resample_kernel_floats(44100, 22050);
		float *kernels = malloc(floats * sizeof(float));
		int ok = content_resample_begin(&resample, 44100, 22050, kernels, floats);
		tone(1000.0, 44100.0, 1);
		content_resample_frames(&resample, kernels, input, FRAMES, 1, 0, FRAMES / 2, output);
		printf("low %d %.2f\n", ok, level(output, FRAMES / 2, 1, 0));
		tone(15000.0, 44100.0, 1);
		content_resample_frames(&resample, kernels, input, FRAMES, 1, 0, FRAMES / 2, output);
		printf("high %d %.2f\n", ok, level(output, FRAMES / 2, 1, 0));
		free(kernels);
		ok = content_resample_begin(&resample, 22050, 22050, NULL, 0) && resample.pass_through &&
			content_resample_kernel_floats(22050, 22050) == 0;
		tone(440.0, 22050.0, 2);
		content_resample_frames(&resample, NULL, input, FRAMES, 2, 0, FRAMES, output);
		for (i = 0; i < FRAMES * 2; i++)
			ok &= output[i] == input[i];
		printf("same %d\n", ok);
	}
	return 0;
}
"""


@pytest.fixture(scope="module")
def results(tmp_path_factory):
    compiler = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not compiler:
        pytest.skip("no C compiler")
    work = tmp_path_factory.mktemp("content_audio")
    (work / "driver.c").write_text(DRIVER)
    binary = work / "driver"
    subprocess.run([compiler, "-std=c99", "-Wall", "-Werror", "-I", str(GAME), "-o", str(binary),
                    str(work / "driver.c"), str(ROOT / "port" / "common" / "content" / "game" / "content_audio.c"), "-lm"], check=True)
    lines = subprocess.run([str(binary)], capture_output=True, text=True, check=True).stdout.splitlines()
    return {tuple(line.split()[:2]) if line.startswith("adpcm") else line.split()[0]: line.split() for line in lines}


@pytest.mark.parametrize("channels", ["1", "2"])
def test_adpcm_blocks_round_trip(results, channels):
    _, _, exact, snr = results[("adpcm", channels)]
    assert exact == "1"
    assert float(snr) > 35.0


def test_the_converter_keeps_what_fits(results):
    _, ok, level = results["low"]
    assert ok == "1"
    assert abs(float(level)) < 0.5


def test_the_converter_takes_out_what_would_fold_back(results):
    _, ok, level = results["high"]
    assert ok == "1"
    assert float(level) < -40.0


def test_the_same_rate_passes_through(results):
    assert results["same"] == ["same", "1"]
