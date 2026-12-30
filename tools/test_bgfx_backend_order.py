"""The bgfx backends a start tries, in order (port/linux/src/
bgfx_backend_order.h, d3d8_bgfx.inl's bg_initialize): on Windows Direct3D
12, Vulkan, then Direct3D 11 (0.9.3, game issue #2205), with the one
display.renderer names first; Vulkan elsewhere; then bgfx's own OpenGL where
the build has it. And the record of starts that did not get going: a start
note found once only skips that start (game issue #2989), found again in a
row it leaves the backend out."""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "port" / "linux" / "src"


def compiler():
	for name in ("cc", "clang", "gcc"):
		if shutil.which(name):
			return name
	pytest.skip("needs a C compiler")


@pytest.fixture(scope="module")
def program(tmp_path_factory):
	built = tmp_path_factory.mktemp("bgfx_backend_order") / "bgfx_backend_order_test"
	subprocess.run([compiler(), "-std=c99", "-Wall", "-Werror", "-I", str(SOURCE),
		str(ROOT / "tools/tests/bgfx_backend_order_test.c"), "-o", str(built)], check=True)
	return built


def order(program, renderer, windows=True, has_gl=True):
	return subprocess.run([str(program), renderer, str(int(windows)), str(int(has_gl))], capture_output=True,
		text=True, check=True).stdout.split()


def test_windows_default_is_direct3d_12_first(program):
	assert order(program, "d3d12") == ["d3d12", "vulkan", "d3d11", "gl"]


def test_windows_vulkan_falls_back_to_direct3d_12_not_11(program):
	# (the 12-15 report: a Vulkan that did not start went to Direct3D 11,
	# which drew the world black)
	assert order(program, "bgfx") == ["vulkan", "d3d12", "d3d11", "gl"]


def test_windows_direct3d_11_chosen_still_falls_back(program):
	assert order(program, "d3d11") == ["d3d11", "d3d12", "vulkan", "gl"]


def test_bgfx_opengl_alone(program):
	assert order(program, "bgfx-gl") == ["gl"]
	assert order(program, "bgfx-gl", windows=False) == ["gl"]


def test_linux_and_android(program):
	assert order(program, "bgfx", windows=False) == ["vulkan", "gl"]
	assert order(program, "bgfx", windows=False, has_gl=False) == ["vulkan"]
	# (bgfx-gl in a build without bgfx's OpenGL: Vulkan, as before)
	assert order(program, "bgfx-gl", windows=False, has_gl=False) == ["vulkan"]


def test_each_backend_once(program):
	for renderer in ("d3d12", "bgfx", "d3d11", "anything"):
		chain = order(program, renderer)
		assert len(chain) == len(set(chain)) == 4


def run(program, *arguments):
	return subprocess.run([str(program), *arguments], capture_output=True, text=True, check=True).stdout.split()


def test_note_found_once_skips_one_start_only(program):
	# (one start closed early, then a second in a row leaves it out; a third
	# changes nothing)
	assert run(program, "notes", "1") == ["once"]
	assert run(program, "notes", "3") == ["once", "left_out", "left_out"]


def test_record_lines(program):
	assert run(program, "record", "vulkan") == ["left_out", "vulkan"]
	assert run(program, "record", "once vulkan") == ["once", "vulkan"]
	assert run(program, "record", "once d3d12") == ["once", "d3d12"]
	assert run(program, "record", "gl") == ["left_out", "gl"]
	for line in ("renderer bgfx", "once", "once metal", "vulkan2", ""):
		assert run(program, "record", line) == ["none", "-"]
