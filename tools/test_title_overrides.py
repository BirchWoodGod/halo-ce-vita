"""The settings a title needs different on a platform or renderer
(port/linux/src/title_overrides.c): the table's entries for each title,
platform and renderer, and how they come and go over a session (the
player's value back as soon as the title is left).

The table is empty now: its first entry (anti-aliasing off for SPV3 and
OpenSauce maps on bgfx's Vulkan, Direct3D and OpenGL, whose depth effects
couldn't read multisampled depth: game issue #3005) went when bgfx's depth
resolve took its place. The session's coming and going is tested with an
entry like it, the test's own (tools/tests/title_overrides_test.c's
STAND_IN)."""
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


def build(folder, stand_in):
	stubs = folder / "stubs"
	stubs.mkdir()
	(stubs / "platform.h").write_text("void platform_log(const char *format, ...);\n")
	# (beside the stand-ins, so that its own folder's platform.h isn't the one found)
	for path in (SOURCE / "title_overrides.c", ROOT / "port/linux/include/title_overrides.h",
			ROOT / "port/linux/include/titles.h", SOURCE / "port_config.h"):
		shutil.copy(path, stubs)
	built = folder / "title_overrides_test"
	subprocess.run([compiler(), "-std=c99", "-Wall", "-Werror", "-I", str(stubs), *(["-DSTAND_IN"] if stand_in else []),
		str(ROOT / "tools/tests/title_overrides_test.c"), "-o", str(built)], check=True)
	return built


@pytest.fixture(scope="module")
def program(tmp_path_factory):
	"""the table with the test's stand-in entry"""
	return build(tmp_path_factory.mktemp("title_overrides_stand_in"), True)


@pytest.fixture(scope="module")
def game_table(tmp_path_factory):
	"""the game's own table"""
	return build(tmp_path_factory.mktemp("title_overrides"), False)


def run(program, *arguments):
	return subprocess.run([str(program), *arguments], capture_output=True, text=True, check=True).stdout


def match(program, content, platform, renderer, title="halo1"):
	return run(program, "match", title, content, platform, renderer).split()


@pytest.mark.parametrize("platform", ["windows", "linux", "macos", "android", "freebsd"])
@pytest.mark.parametrize("renderer", ["metal", "vulkan", "d3d11", "d3d12", "bgfx-gl", "opengl", "native-vulkan"])
@pytest.mark.parametrize("content", ["spv3", "opensauce", "spv3+opensauce", "none"])
def test_game_keeps_the_players_everywhere(game_table, platform, renderer, content):
	"""#3005 fixed: SPV3 keeps the player's anti-aliasing on every renderer"""
	assert match(game_table, content, platform, renderer) == []


def test_game_session_never_overrides(game_table):
	output = run(game_table, "session", "d3d12", "halo1:none,1", "halo1:spv3+opensauce,1", "halo1:opensauce,1",
		"halo1:none,1").splitlines()
	assert output == ["anti_aliasing=msaa2x|-"] * 4


@pytest.mark.parametrize("platform", ["windows", "linux", "macos", "android", "freebsd"])
@pytest.mark.parametrize("renderer", ["vulkan", "d3d11", "d3d12", "bgfx-gl"])
@pytest.mark.parametrize("content", ["spv3", "opensauce", "spv3+opensauce"])
def test_entry_for_its_content_and_renderers(program, platform, renderer, content):
	assert match(program, content, platform, renderer) == ["display.anti_aliasing=off"]


@pytest.mark.parametrize("renderer", ["metal", "opengl", "native-vulkan", "native", "unknown"])
def test_other_renderers_keep_the_players(program, renderer):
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
