"""The bgfx testers' numbers (debug.bgfx_telemetry, port/linux/src/
bgfx_telemetry.h and d3d8_bgfx.inl) and the bgfx tester build that turns
them on (a version <VERSION>-bgfx.<n>, tools/version.py): the frame-time
math, the compile counts, the once-per-kind failure line, the minute's
timer, and the gate, which only a tester build opens (telemetry on), never a
release, nightly or test build. bgfx is the default of every 64-bit build
since 0.9.3, a tester build or not."""
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "port" / "linux" / "src"
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(Path(__file__).resolve().parent))

from tools import bgfx_build, version as version_tool  # noqa: E402
import test_port_config  # noqa: E402

test_port_config.DEFINES.setdefault("bgfx_tester", [*test_port_config.DEFINES["desktop"], "-DHALO_BGFX_TESTER"])
# (the Android app's, tools/android64_build.py: 64-bit, its own Vulkan
# renderer and bgfx beside it, and the tester build's)
test_port_config.DEFINES.setdefault("android_bgfx", [*test_port_config.DEFINES["android"], "-DHALO_64BIT",
	"-DHALO_VULKAN", "-DHALO_BGFX"])
test_port_config.DEFINES.setdefault("android_bgfx_tester", [*test_port_config.DEFINES["android_bgfx"],
	"-DHALO_BGFX_TESTER"])


def compiler():
	for name in ("cc", "clang", "gcc"):
		if shutil.which(name):
			return name
	pytest.skip("needs a C compiler")


@pytest.fixture(scope="module")
def program(tmp_path_factory):
	built = tmp_path_factory.mktemp("bgfx_telemetry") / "bgfx_telemetry_test"
	subprocess.run([compiler(), "-std=c99", "-Wall", "-Werror", "-I", str(SOURCE),
		str(ROOT / "tools/tests/bgfx_telemetry_test.c"), "-o", str(built)], check=True)
	return built


def run(program, *arguments):
	return subprocess.run([str(program), *map(str, arguments)], capture_output=True, text=True,
		check=True).stdout


def numbers(program, *arguments):
	return {key: float(value) for key, value in re.findall(r"^(\w+)=(.*)$", run(program, *arguments), re.M)}


def test_frames_min_avg_max(program):
	got = numbers(program, "frames", 8, 8, 16, 4)
	assert got["count"] == 4
	assert got["min"] == 4.0 and got["max"] == 16.0
	assert got["avg"] == 9.0
	assert got["hitches"] == 0


def test_p99_of_steady_frames_with_one_spike(program):
	# (99 frames of 8.33 ms and one of 40: the 99th is still a steady one)
	got = numbers(program, "frames", *([8.33] * 99), 40)
	assert got["p99"] == pytest.approx(8.4, abs=0.001)
	assert got["max"] == 40.0
	# (two spikes in 100: the 99th frame is one)
	got = numbers(program, "frames", *([8.33] * 98), 40, 41)
	assert got["p99"] == pytest.approx(40.1, abs=0.001)


def test_percentile_never_past_the_max(program):
	got = numbers(program, "frames", 6.94, 6.94, 6.94)
	assert got["p99"] == got["max"] == 6.94
	assert got["p50"] == 6.94


def test_long_frames_and_hitches(program):
	# (past the histogram's 100 ms: the percentile is the max itself)
	got = numbers(program, "frames", 5, 5, 50, 250.5)
	assert got["hitches"] == 2
	assert got["p99"] == 250.5
	assert got["max"] == 250.5


def test_no_frames(program):
	got = numbers(program, "frames")
	assert got == {"count": 0, "min": 0, "avg": 0, "p50": 0, "p99": 0, "max": 0, "hitches": 0}


def test_negative_time_ignored(program):
	got = numbers(program, "frames", -1, 10)
	assert got["count"] == 1 and got["min"] == 10.0


def test_compiles(program):
	got = numbers(program, "compiles", 2.5, 30, 0.5)
	assert got == {"count": 3, "total": 33.0, "slowest": 30.0}
	# (a frame that made none does not set the slowest)
	assert numbers(program, "compiles") == {"count": 0, "total": 0, "slowest": 0}


def test_failure_logged_once_per_kind(program):
	assert run(program, "failures", 0, 0, 3, 0, 3, 8).split() == ["1", "0", "1", "0", "0", "1"]


def test_every_minute(program):
	# (the first frame starts the count; a long stall moves the next from then)
	assert run(program, "due", 100, 130, 160, 161, 220, 221, 500, 559, 560).split() == \
		["0", "0", "1", "0", "1", "0", "1", "0", "1"]


@pytest.mark.parametrize("given,tester", [
	("0.9.3-bgfx.1", True),
	("0.9.2b-bgfx.12", True),
	("0.9.3", False),
	("0.9.2b", False),
	("0.9.2b-nightly.202612010000", False),
	("0.9.2b-testing.202612010000", False),
	("0.9.2b-dev", False),
	("0.9.3-bgfx", False),
	("0.9.3-bgfx.1-extra", False),
	("", False),
])
def test_tester_version(monkeypatch, given, tester):
	monkeypatch.setenv("HALO_VERSION", given)
	monkeypatch.delenv("HALO_RELEASE_BUILD", raising=False)
	assert version_tool.bgfx_tester() is tester
	assert ("-DHALO_BGFX_TESTER" in bgfx_build.bgfx_include_flags()) is tester
	if tester:
		# (a custom build: no update channel, never the release's updater)
		assert version_tool.update_channel() == ""
		assert version_tool.channel() == "custom"


def test_release_never_a_tester(monkeypatch):
	monkeypatch.setenv("HALO_VERSION", "0.9.3-bgfx.1")
	monkeypatch.setenv("HALO_RELEASE_BUILD", "1")
	assert not version_tool.bgfx_tester()
	assert "-DHALO_BGFX_TESTER" not in bgfx_build.bgfx_include_flags()


@pytest.fixture(scope="module")
def config_programs(tmp_path_factory):
	cc = compiler()
	folder = tmp_path_factory.mktemp("bgfx_tester_config")
	return {kind: test_port_config.build(cc, kind, folder / kind) for kind in ("desktop", "bgfx_tester", "android_bgfx",
		"android_bgfx_tester")}


@pytest.mark.parametrize("kind,renderer,telemetry", [
	("desktop", "bgfx", "false"),
	("bgfx_tester", "bgfx", "true"),
	("android_bgfx", "bgfx", "false"),
	("android_bgfx_tester", "bgfx", "true"),
])
def test_defaults(config_programs, tmp_path, kind, renderer, telemetry):
	case = test_port_config.Case(config_programs[kind], tmp_path / kind)
	values, _ = case.get("display.renderer", "debug.bgfx_telemetry")
	assert values["display.renderer"] == renderer
	assert values["debug.bgfx_telemetry"] == telemetry
	# (OpenGL one choice away, and kept)
	case.run("write", "display.renderer", "gl")
	values, _ = case.get("display.renderer")
	assert values["display.renderer"] == "gl"


def test_tester_file_back_on_a_release(config_programs, tmp_path):
	"""A config.toml the tester build wrote, read by a release: the renderer
	follows the release's own default, bgfx too (the tester's is never
	written as a value), telemetry goes back off, and nothing is asked
	about."""
	folder = tmp_path / "shared"
	tester = test_port_config.Case(config_programs["bgfx_tester"], folder)
	tester.get("display.renderer")
	values, _ = test_port_config.Case(config_programs["desktop"], folder).get("display.renderer",
		"debug.bgfx_telemetry")
	assert values["display.renderer"] == "bgfx"
	assert values["debug.bgfx_telemetry"] == "false"
	count, _ = test_port_config.pending(test_port_config.Case(config_programs["desktop"], folder))
	assert count == 0


def test_android_tester_file_back_on_a_release(config_programs, tmp_path):
	"""The same on the phone: the tester build's bgfx default is never
	written as a value, so a release reading its file follows its own, bgfx."""
	folder = tmp_path / "android"
	values, _ = test_port_config.Case(config_programs["android_bgfx_tester"], folder).get("display.renderer")
	assert values["display.renderer"] == "bgfx"
	values, _ = test_port_config.Case(config_programs["android_bgfx"], folder).get("display.renderer")
	assert values["display.renderer"] == "bgfx"
	count, _ = test_port_config.pending(test_port_config.Case(config_programs["android_bgfx"], folder))
	assert count == 0


@pytest.mark.parametrize("kind", ["android_bgfx", "android_bgfx_tester"])
def test_android_one_renderer_setting(config_programs, tmp_path, kind):
	"""The phone's table names display.renderer once (its own entry, not
	the desktop's as well)."""
	_, output = test_port_config.Case(config_programs[kind], tmp_path / kind).run("duplicates")
	assert "duplicates=none" in output


def test_no_metal_question_where_metal_is_the_default():
	header = (SOURCE / "port_config.h").read_text()
	guard = re.search(r"#if (defined\(HALO_BGFX\) && defined\(__APPLE__\).*?)\n#define HALO_METAL_ASK", header,
		re.S).group(1)
	assert "!defined(HALO_BGFX_DEFAULT)" in guard


def test_every_create_is_checked():
	"""Each bgfx_create_ the renderer calls is one the failure check wraps."""
	renderer = (SOURCE / "d3d8_bgfx.inl").read_text()
	wrapped = set(re.findall(r"^#define (bgfx_create_\w+)\(\.\.\.\)", renderer, re.M))
	called = set()
	for name in ("d3d8_bgfx.inl", "opensauce_postprocess_bgfx.inl"):
		called |= set(re.findall(r"\b(bgfx_create_\w+)\(", (SOURCE / name).read_text()))
	assert called - wrapped == set()
	# (the checks come before every call)
	before = renderer[:renderer.index("#define bgfx_create_texture(")]
	assert not re.search(r"\bbgfx_create_\w+\(", before)


def test_mac_patch_matches_the_renderer():
	"""The Metal compile counters: the bgfx patch's struct and the
	renderer's declaration of it agree, field for field."""
	patch = (ROOT / "tools/bgfx-patches/0001-metal-compile-stats.patch").read_text()
	renderer = (SOURCE / "d3d8_bgfx.inl").read_text()
	theirs = re.search(r"struct bgfx_mtl_stats_t\n\+\{\n(.*?)\n\+\};", patch, re.S).group(1)
	ours = re.search(r"struct bgfx_mtl_stats_t\n\{\n(.*?)\n\};", renderer, re.S).group(1)
	assert struct_fields(theirs) == struct_fields(ours)


def struct_fields(text):
	"""a struct's field lines, without comments, blank lines or a patch's +"""
	lines = (line.strip().lstrip("+").strip() for line in text.splitlines())
	return [line for line in lines if line and not line.startswith(("/*", "//"))]
