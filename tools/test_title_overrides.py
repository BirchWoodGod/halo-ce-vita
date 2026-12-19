"""The settings a title needs different on a platform or renderer
(port/linux/src/title_overrides.c): the table's entries for each title,
platform and renderer, and how they come and go over a session (the
player's value back as soon as the title is left).

First entry: SPV3 and OpenSauce maps (Halo 1, titles.h's title_current) on bgfx with Vulkan, Direct3D 11,
Direct3D 12 or bgfx's OpenGL turn anti-aliasing off while the map's
post-processing is drawn, since its depth effects can't read multisampled
depth there (game issue #3005); Metal and the OpenGL renderer keep the
player's."""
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
	folder = tmp_path_factory.mktemp("title_overrides")
	stubs = folder / "stubs"
	stubs.mkdir()
	(stubs / "platform.h").write_text("void platform_log(const char *format, ...);\n")
	(stubs / "opensauce_postprocess.h").write_text("int opensauce_postprocess_drawn(void);\n")
	# (beside the stand-ins, so that its own folder's platform.h isn't the one found)
	for path in (SOURCE / "title_overrides.c", ROOT / "port/linux/include/title_overrides.h",
			ROOT / "port/linux/include/titles.h", SOURCE / "port_config.h"):
		shutil.copy(path, stubs)
	built = folder / "title_overrides_test"
	subprocess.run([compiler(), "-std=c99", "-Wall", "-Werror", "-I", str(stubs),
		str(stubs / "title_overrides.c"), str(ROOT / "tools/tests/title_overrides_test.c"), "-o", str(built)],
		check=True)
	return built


def run(program, *arguments):
	return subprocess.run([str(program), *arguments], capture_output=True, text=True, check=True).stdout


def match(program, content, platform, renderer, title="halo1"):
	return run(program, "match", title, content, platform, renderer).split()


@pytest.mark.parametrize("platform", ["windows", "linux", "macos", "android", "freebsd"])
@pytest.mark.parametrize("renderer", ["vulkan", "d3d11", "d3d12", "bgfx-gl"])
@pytest.mark.parametrize("content", ["spv3", "opensauce", "spv3+opensauce"])
def test_msaa_off_where_depth_cannot_be_read(program, platform, renderer, content):
	assert match(program, content, platform, renderer) == ["display.anti_aliasing=off"]


@pytest.mark.parametrize("renderer", ["metal", "opengl", "native-vulkan", "native", "unknown"])
def test_metal_and_opengl_keep_the_players(program, renderer):
	assert match(program, "spv3+opensauce", "macos", renderer) == []
	assert match(program, "spv3+opensauce", "linux", renderer) == []


@pytest.mark.parametrize("renderer", ["vulkan", "d3d12", "metal"])
def test_other_content_keeps_the_players(program, renderer):
	assert match(program, "none", "windows", renderer) == []


@pytest.mark.parametrize("title", ["halo2", "halo3", "stubbs", "shadowrun"])
def test_other_titles_keep_the_players(program, title):
	assert match(program, "spv3+opensauce", "windows", "d3d12", title=title) == []


def test_session_only_and_back(program):
	"""Halo, then an SPV3 level on Direct3D 12, a map without post-processing
	drawn, then Halo again: off only while it is needed, the player's MSAA
	2x back after, one log line each way."""
	output = run(program, "session", "d3d12", "halo1:none,1", "halo1:spv3+opensauce,1", "halo1:spv3+opensauce,1",
		"halo1:opensauce,0", "halo1:none,1").splitlines()
	assert output[:5] == [
		"anti_aliasing=msaa2x|-",
		"anti_aliasing=off|OFF IN SPV3 ON THIS RENDERER",
		"anti_aliasing=off|OFF IN SPV3 ON THIS RENDERER",
		"anti_aliasing=msaa2x|-",
		"anti_aliasing=msaa2x|-",
	]
	log = output[5:]
	assert len(log) == 2
	assert log[0].startswith('settings: display.anti_aliasing = "off" for this session on d3d12:')
	assert "#3005" in log[0]
	assert log[1] == "settings: display.anti_aliasing is the player's own again"


def test_note_names_the_map_outside_spv3(program):
	output = run(program, "session", "vulkan", "halo1:opensauce,1").splitlines()
	assert output[0] == "anti_aliasing=off|OFF FOR THIS MAP ON THIS RENDERER"


def test_metal_session_never_overrides(program):
	output = run(program, "session", "metal", "halo1:spv3+opensauce,1", "halo1:none,1").splitlines()
	assert output == ["anti_aliasing=msaa2x|-", "anti_aliasing=msaa2x|-"]
