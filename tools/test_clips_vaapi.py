"""The clips' H.264 encoder on Linux (port/linux/src/capture_clips_vaapi.c,
FFmpeg's h264_vaapi, libva loaded at run time by port/linux/src/va_loader)
against a stand-in for libva (tools/tests/clips_vaapi_mock.c), over the
FFmpeg a Linux build made (python3 configure.py, then ninja linux or
linux64): without libva and without an encoder, clips fall back to FFmpeg's
software MPEG-4 Part 2 as before VAAPI; with one, through either of its
entry points, H.264 is picked, the encoder opens, encodes the pictures sent
and the clip is written."""

import os
import shlex
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
TESTS = ROOT / "tools" / "tests"
PLATFORM = ROOT / "port" / "linux" / "src"
LIBRARIES = ["libavformat", "libavcodec", "libswscale", "libswresample", "libavutil"]
# (capture_clips_vaapi.h's)
FOUND, NO_LIBVA, NO_ENCODER = 0, 1, 2


def ffmpeg_of(name):
    """a Linux build's FFmpeg with VAAPI (build/<name>/ffmpeg), and the
    compiler and flags it was configured with (its configure.stamp), or None"""
    folder = ROOT / "build" / name / "ffmpeg"
    stamp = folder / "configure.stamp"
    archives = [folder / "build" / library / f"{library}.a" for library in LIBRARIES]
    if not stamp.is_file() or not (folder / "va" / "libva_loader.a").is_file() or \
            not all(archive.is_file() for archive in archives):
        return None
    options = dict(line.split("=", 1) for line in stamp.read_text().splitlines() if "=" in line)
    return {
        "folder": folder,
        "archives": archives,
        "cc": options["--cc"],
        "cflags": shlex.split(options.get("--extra-cflags", "")),
        "ldflags": shlex.split(options.get("--extra-ldflags", "")),
    }


@pytest.fixture(scope="module")
def programs(tmp_path_factory):
    ffmpeg = next((found for found in map(ffmpeg_of, ("linux64", "linux")) if found), None)
    if not ffmpeg:
        pytest.skip("no Linux build's FFmpeg with VAAPI (python3 configure.py, ninja linux)")
    directory = tmp_path_factory.mktemp("clips_vaapi")
    folder = ffmpeg["folder"]
    include = folder / "va" / "include"
    mock = directory / "libva-mock.so"
    subprocess.run([ffmpeg["cc"], *ffmpeg["cflags"], "-fPIC", "-shared", "-std=gnu11", "-O1", "-I", str(include),
                    str(TESTS / "clips_vaapi_mock.c"), *ffmpeg["ldflags"], "-o", str(mock)], check=True)
    # (the loader looks for the stand-in where MOCK_LIBVA says: clips_vaapi_test.c)
    declaration = directory / "mock_libva_path.h"
    declaration.write_text("const char *mock_libva_path(void);\n")
    program = directory / "clips_vaapi_test"
    subprocess.run([ffmpeg["cc"], *ffmpeg["cflags"], "-std=gnu11", "-O1", "-g", "-DHALO_CLIPS_VAAPI",
                    "-DVA_LOADER_LIBVA=mock_libva_path()", "-DVA_LOADER_LIBVA_DRM=mock_libva_path()",
                    "-include", str(declaration), "-I", str(PLATFORM), "-I", str(folder / "src"),
                    "-I", str(folder / "build"), "-I", str(include),
                    str(TESTS / "clips_vaapi_test.c"), str(PLATFORM / "capture_clips_vaapi.c"),
                    str(PLATFORM / "va_loader" / "va_loader.c"),
                    "-Wl,--start-group", *map(str, ffmpeg["archives"]), "-Wl,--end-group",
                    *ffmpeg["ldflags"], "-no-pie", "-ldl", "-lpthread", "-lm", "-o", str(program)], check=True)
    return program, mock


def run(programs, *arguments, libva=True, **environment):
    program, mock = programs
    env = {key: value for key, value in os.environ.items() if not key.startswith("MOCK_")}
    if libva:
        env["MOCK_LIBVA"] = str(mock)
    env.update(environment)
    result = subprocess.run([str(program), *arguments], capture_output=True, text=True, env=env, timeout=120)
    return result.returncode, result.stdout + result.stderr


def test_no_libva(programs):
    code, output = run(programs, "find", "/dev/null", libva=False)
    assert code == 0 and f"result={NO_LIBVA} " in output, output
    # (the software encoder, as before VAAPI)
    code, output = run(programs, "pick", "/dev/null", libva=False)
    assert code == 0 and "picked=mpeg4\nline=clips: MPEG-4 (software; no libva)" in output, output


def test_no_encoder(programs):
    # (a driver that only decodes, nouveau's)
    code, output = run(programs, "find", "/dev/null")
    assert code == 0 and f"result={NO_ENCODER} " in output, output
    code, output = run(programs, "pick", "/dev/null")
    assert code == 0 and "picked=mpeg4\nline=clips: MPEG-4 (software; no VAAPI H.264 encoder)" in output, output


def test_no_display(programs):
    code, output = run(programs, "find", "/dev/null", MOCK_VA_ENCODER="1", MOCK_VA_NO_DISPLAY="1")
    assert code == 0 and f"result={NO_ENCODER} " in output, output


def test_no_device(programs, tmp_path):
    code, output = run(programs, "find", str(tmp_path / "renderD128"), MOCK_VA_ENCODER="1")
    assert code == 0 and f"result={NO_ENCODER} " in output, output


@pytest.mark.parametrize("entrypoint", ["1", "lp"])
def test_found(programs, entrypoint):
    code, output = run(programs, "find", "/dev/null", MOCK_VA_ENCODER=entrypoint)
    assert code == 0 and f"result={FOUND} name=/dev/null" in output, output
    code, output = run(programs, "pick", "/dev/null", MOCK_VA_ENCODER=entrypoint)
    assert code == 0 and "picked=h264_vaapi\nline=clips: H.264 (VAAPI, /dev/null)" in output, output


@pytest.mark.parametrize("entrypoint", ["1", "lp"])
def test_clip_encoded_and_written(programs, entrypoint, tmp_path):
    clip = tmp_path / "clip.mp4"
    code, output = run(programs, "encode", "/dev/null", "150", str(clip), MOCK_VA_ENCODER=entrypoint)
    assert code == 0, output
    assert "opened=1" in output and "written=1" in output, output
    assert "mock: context 1280x720" in output, output
    fields = dict(part.split("=") for part in next(line for line in output.splitlines()
                                                   if line.startswith("packets=")).split())
    # (a picture each, a key frame every 120: two; the SPS and PPS as the
    # MP4's extradata)
    assert int(fields["packets"]) == 150 and int(fields["keys"]) == 2 and int(fields["extradata"]) > 0, output
    # (each picture reached the GPU's frame: the stand-in saw its shade)
    assert "150 pictures encoded, luma 81" in output, output
    data = clip.read_bytes()
    assert data[4:8] == b"ftyp" and b"avcC" in data, data[:64]
