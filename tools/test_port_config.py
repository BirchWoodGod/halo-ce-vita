"""Check config.toml's handling of defaults (port/linux/src/port_config.c).

Builds port_config.c on its own with tools/tests/port_config_test.c (SDL's
few functions stood in for with the C library), once for each kind of build
whose defaults differ, and runs it on config.toml files of each history a
player's can have:

- a new file: every setting commented out at its default;
- a file from before config_version, every setting written as a value:
  values at this version's default are commented out, every other kept
  (an earlier default may be the player's choice);
- a file of this layout that an older version then ran on, which added each
  commented-out setting again as a value at its default: left alone until the
  player answers the question about the new defaults, then those values are
  taken out ("use the new settings") or stay ("keep mine");
- a file of the previous release, with the old defaults commented out: the
  settings keep their old values and the file stays as it is, the player is
  asked once, "keep mine" writes the old values and "use the new settings"
  lets them follow the new defaults; the question never comes again;
- a file with a setting under its older name: a value the player chose
  goes on under the new one, and the old name's lines are taken out;
- a file with a retired setting (debug.solo_game): it loads, its value
  carries over to the setting that took its place once, and its lines go;
- a 0.9.0 file with the Guide's names (controls.guide, [guide]): each value
  goes on under DELTA's name, unasked, and [guide] goes;
- a new file's layout: the top block, each section once with its note, and
  the Advanced part ([debug], [console]) last;
- the per-platform defaults of each build (DEFAULTS below).
- the dedicated server's file: only the settings it reads; the game's
  settings it leaves out still load from an older file, which stays as it is.

Needs only a C compiler. Usage: test_port_config.py [--cc clang] [--jobs N]
(each build kind's tests run in a process of their own, one for each core)
"""

import argparse
import concurrent.futures
import itertools
import os
import re
import resource
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

# the defaults this version gives each kind of build, for the settings whose
# default is not the same everywhere or changed in this version
DEFAULTS = {
	"desktop": {
		"display.renderer": "bgfx",
		"display.anti_aliasing": "msaa2x",
		"display.shadow_resolution": "256",
		"network.tunnel_port": "2302",
		"game.start_with_one_player": "true",
		"audio.hrtf": "on",
		"display.player_names": "none",
		"display.follow_camera": "off",
		"network.team_change": "off",
		"audio.resampling": "xbox",
		"audio.loudness": "xbox",
		"lua.scripts": "true",
		"display.menus_engine": "overlay",
		"game.forge": "true",
		"audio.voice_chat": "push_to_talk",
		"display.anisotropic_filtering": "16",
		"display.full_model_detail": "true",
	},
	"desktop32": {
		"display.anti_aliasing": "off",
		"display.shadow_resolution": "256",
		"audio.buffer_frames": "512",
		"network.tunnel_port": "2302",
		"game.start_with_one_player": "true",
		"audio.hrtf": "on",
		"display.player_names": "none",
		"display.follow_camera": "off",
		"network.team_change": "off",
		"audio.resampling": "xbox",
		"audio.loudness": "xbox",
		"display.menus_engine": "overlay",
		# (game.forge: added below where this build has it)
		"audio.voice_chat": "push_to_talk",
		"display.anisotropic_filtering": "0",
		"display.full_model_detail": "false",
	},
	"android": {
		"display.anti_aliasing": "off",
		"display.shadow_resolution": "256",
		"audio.buffer_frames": "1024",
		"network.tunnel_port": "2302",
		"game.start_with_one_player": "true",
		"audio.hrtf": "on",
		"display.player_names": "none",
		"display.follow_camera": "off",
		"network.team_change": "off",
		"audio.resampling": "xbox",
		"audio.loudness": "xbox",
		"display.menus_engine": "overlay",
		"game.forge": "true",
		"audio.voice_chat": "push_to_talk",
	},
	"server": {
		"display.anti_aliasing": "off",
		"display.shadow_resolution": "128",
		"network.tunnel_port": "0",
		"game.start_with_one_player": "false",
		"display.player_names": "none",
		"display.follow_camera": "off",
		"network.team_change": "off",
	},
	# (a console's build, one on the shared GL layer: Headphone 3D stays off,
	# the original Xbox having its own hardware path, and the port random)
	"console": {
		"display.anti_aliasing": "off",
		"display.shadow_resolution": "256",
		"network.tunnel_port": "0",
		"game.start_with_one_player": "true",
		"audio.hrtf": "off",
		"audio.resampling": "xbox",
		"audio.loudness": "xbox",
		"display.player_names": "none",
		"display.follow_camera": "off",
		"network.team_change": "off",
		"display.menus_engine": "widgets",
		"display.anisotropic_filtering": "0",
		"display.full_model_detail": "false",
	},
}

# (desktop32 built on the Mac, __APPLE__ taken away and no __linux__, has no
# HALO_MCC, which Forge's settings are under; on Linux it has them)
if sys.platform.startswith("linux"):
	DEFAULTS["desktop32"]["game.forge"] = "true"

# the settings an existing file would see change, for each kind of build, with
# the value the previous release had (the dedicated server is not asked: its
# defaults are its own)
OLD = {
	"display.menus": "xbox",
	"display.renderer": "gl",
	"display.anti_aliasing": "off",
	"display.shadow_resolution": "128",
	"audio.buffer_frames": "512",
	"network.tunnel_port": "0",
	"game.start_with_one_player": "false",
	"audio.hrtf": "off",
	"display.player_names": "all",
	"display.follow_camera": "long_waits",
	"network.team_change": "balanced",
	"audio.resampling": "sinc",
	"audio.loudness": "louder",
	"lua.scripts": "false",
	"display.menus_engine": "widgets",
	"game.forge": "false",
	"audio.voice_chat": "off",
	"display.anisotropic_filtering": "0",
	"display.full_model_detail": "false",
}
CHANGED = {
	"desktop": ["display.menus", "display.anti_aliasing", "display.shadow_resolution", "network.tunnel_port", "game.start_with_one_player", "audio.hrtf", "display.player_names", "display.follow_camera", "network.team_change", "audio.resampling", "audio.loudness", "lua.scripts", "display.renderer", "display.menus_engine", "game.forge", "audio.voice_chat", "display.anisotropic_filtering", "display.full_model_detail"],
	"desktop32": ["display.menus", "display.shadow_resolution", "network.tunnel_port", "game.start_with_one_player", "audio.hrtf", "display.player_names", "display.follow_camera", "network.team_change", "audio.resampling", "audio.loudness", "display.menus_engine", "audio.voice_chat"],
	"android": ["display.menus", "display.shadow_resolution", "audio.buffer_frames", "network.tunnel_port", "game.start_with_one_player", "audio.hrtf", "display.player_names", "display.follow_camera", "network.team_change", "audio.resampling", "audio.loudness", "display.menus_engine", "audio.voice_chat", "game.forge"],
	"server": [],
	"console": ["display.menus", "display.shadow_resolution", "game.start_with_one_player", "display.follow_camera", "network.team_change",
		"audio.resampling", "audio.loudness"],
}
if sys.platform.startswith("linux"):
	CHANGED["desktop32"].append("game.forge")
# the changes of the second question (game.defaults_answered = 2), the
# third (3), the fourth (4), the fifth (5) and the latest
# (CONFIG_DEFAULTS_GENERATION): a file answered for an earlier one is asked
# about the later ones only
SECOND = ["network.tunnel_port"]
THIRD = ["game.start_with_one_player"]
FOURTH = ["audio.hrtf"]
FIFTH = ["display.player_names", "display.follow_camera", "network.team_change"]
LATEST = ["audio.resampling", "audio.loudness", "lua.scripts", "display.renderer", "display.menus_engine", "game.forge",
	"audio.voice_chat",
	"display.anisotropic_filtering", "display.full_model_detail"]
# (the seventh, the original Xbox's 4:3 picture, is the Xbox's only, which
# asks nothing: test_xbox_follows_new_defaults; the sixth, audio.resampling,
# the eighth, audio.loudness, the tenth, lua.scripts (the builds with Lua's
# only), and the eleventh, bgfx on the 64-bit builds (the ninth went unused),
# are all asked after the fifth; the twelfth, the Steam Link's Performance
# preset, is the Steam Link's only: test_steamlink_preset; the fourteenth
# went unused; the fifteenth, the menus' settings pages on the overlay, the
# Guide's builds' only, and not a file that names the Xbox menus:
# test_menus_engine_xbox_set; the sixteenth, display.glow's retired
# "shafts", where OpenGL draws them: test_retired_values; the seventeenth,
# Forge, push to talk, anisotropic filtering and full model detail on the
# computers, after the fifth)
GENERATION = "17"
NEW = {"display.menus": "chupathingy"}

# the macros each kind of build is compiled with; the others are not macOS
# (whose own defaults the native build checks on a Mac)
DEFINES = {
	"desktop": ["-DHALO_64BIT", "-DHALO_GAME_BROWSER", "-DHALO_BGFX", "-DHALO_LUA"],
	"desktop32": ["-U__APPLE__", "-DHALO_GAME_BROWSER"],
	"android": ["-U__APPLE__", "-DHALO_ANDROID", "-DHALO_GAME_BROWSER"],
	"server": ["-U__APPLE__", "-DHALO_SERVER", "-DHALO_64BIT", "-DHALO_GAME_BROWSER"],
	"console": ["-U__APPLE__", "-DHALO_CONSOLE", "-DHALO_CONSOLE_GL_LAYER", "-DHALO_GAME_BROWSER"],
	# (the original Xbox's: the settings only, test_xbox_follows_new_defaults)
	"xbox": ["-U__APPLE__", "-DHALO_CONSOLE", "-DHALO_XBOX_CONSOLE", "-D_strnicmp=strncasecmp"],
	# (the Steam Link's, a Chupathingy32 build: display.preset only, test_steamlink_preset)
	"steamlink": ["-U__APPLE__", "-DHALO_STEAMLINK", "-DHALO_CONSOLE_PERFORMANCE_MODE", "-DHALO_GAME_BROWSER"],
	# (the Xbox 360's, whose own look is the Xbox's too: test_old_chupathingy_potato)
	"x360": ["-U__APPLE__", "-DHALO_CONSOLE", "-DHALO_XBOX360_CONSOLE", "-DHALO_CONSOLE_GL_LAYER"],
	# (the Wii U's, and a 64-bit Windows or Linux build's, with the glow,
	# wherever the test runs: test_lighting_older_values)
	"wiiu": ["-U__APPLE__", "-DHALO_CONSOLE", "-DHALO_WIIU_CONSOLE", "-DHALO_CONSOLE_GL_LAYER"],
	"desktop_glow": ["-U__APPLE__", "-DHALO_64BIT", "-DHALO_GAME_BROWSER", "-DHALO_BGFX", "-DHALO_LUA"],
	# (the Steam Deck build's, a 64-bit Linux build with its own defaults and
	# Guide page: configure.py --steam-deck)
	"steamdeck": ["-U__APPLE__", "-DHALO_64BIT", "-DHALO_GAME_BROWSER", "-DHALO_BGFX", "-DHALO_LUA", "-DHALO_STEAM_DECK"],
	# (a 64-bit Windows build's renderer default, Direct3D 12, without the rest
	# of _WIN32: test_windows_renderer_default)
	"windows64": ["-U__APPLE__", "-DHALO_64BIT", "-DHALO_GAME_BROWSER", "-DHALO_BGFX", "-DHALO_LUA",
		"-DHALO_BGFX_D3D12_DEFAULT"],
	# (configure.py --console-limits: a desktop build with the console's
	# tables, never a release: test_value_lists_agree's Forge caps)
	"desktop_console_limits": ["-U__APPLE__", "-DHALO_64BIT", "-DHALO_GAME_BROWSER", "-DHALO_BGFX", "-DHALO_LUA",
		"-DHALO_CONSOLE_LIMITS", "-Wno-unused-function"],
}

STUB_PLATFORM = """#include <stddef.h>
void platform_log(const char *format, ...);
"""

STUB_POSIX = """#include <dirent.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
typedef unsigned long posix_ulong;
struct posix_file_information
{
	posix_ulong flags, size_low, size_high, modification_seconds, modification_nanoseconds,
		access_seconds, access_nanoseconds, creation_seconds, creation_nanoseconds;
};
static int posix_stat(const char *path, struct posix_file_information *information)
{
	struct stat st;

	if (stat(path, &st) != 0)
		return -1;
	information->flags = 0;
	information->size_low = (posix_ulong)st.st_size;
	information->size_high = 0;
	information->modification_seconds = (posix_ulong)st.st_mtime;
	information->modification_nanoseconds = 0;
	return 0;
}
static inline int posix_find_entry_case_insensitive(const char *directory, const char *name, char *found, unsigned long size)
{
	DIR *folder = opendir(directory);
	struct dirent *entry;
	int matched = 0;

	if (!folder)
		return 0;
	while (!matched && (entry = readdir(folder)) != NULL)
	{
		if (!strcasecmp(entry->d_name, name))
		{
			strncpy(found, entry->d_name, size - 1);
			found[size - 1] = 0;
			matched = 1;
		}
	}
	closedir(folder);
	return matched;
}
"""

STUB_SDL = """#include <stdbool.h>
#include <stddef.h>
const char *SDL_GetBasePath(void);
bool SDL_CreateDirectory(const char *path);
void *SDL_LoadFile(const char *path, size_t *size);
typedef struct SDL_IOStream SDL_IOStream;
SDL_IOStream *SDL_IOFromFile(const char *file, const char *mode);
size_t SDL_WriteIO(SDL_IOStream *context, const void *data, size_t size);
bool SDL_FlushIO(SDL_IOStream *context);
bool SDL_CloseIO(SDL_IOStream *context);
bool SDL_RenamePath(const char *old_path, const char *new_path);
bool SDL_RemovePath(const char *path);
bool SDL_SaveFile(const char *path, const void *data, size_t size);
void SDL_free(void *memory);
enum { SDL_PATHTYPE_NONE, SDL_PATHTYPE_FILE, SDL_PATHTYPE_DIRECTORY, SDL_PATHTYPE_OTHER };
typedef struct { int type; long long size; long long modify_time; } SDL_PathInfo;
bool SDL_GetPathInfo(const char *path, SDL_PathInfo *info);
int SDL_strncasecmp(const char *first, const char *second, size_t length);
"""


def build(cc, kind, directory, rows=False):
	"""The test program for a kind of build, in directory; with rows, with
	the settings rows too (settings_rows.c, as the Guide's build has them:
	tools/tests/settings_rows_test.c's commands after "rows")."""
	source = directory / "source"
	(source / "SDL3").mkdir(parents=True, exist_ok=True)
	shutil.copy(ROOT / "port/linux/src/port_config.c", source)
	if rows:
		for name in ("settings_rows.c", "settings_rows.h", "steam_client_bridge.h", "workshop_decisions.h", "launcher.h",
			"modern_lighting.h", "capture.h"):
			shutil.copy(ROOT / "port/linux/src" / name, source)
	shutil.copy(ROOT / "port/linux/src/port_config.h", source)
	shutil.copy(ROOT / "port/linux/src/launcher.h", source)
	shutil.copy(ROOT / "port/linux/src/packaged_install.h", source)
	shutil.copy(ROOT / "port/linux/src/config_template_repair.h", source)
	shutil.copy(ROOT / "port/linux/src/steam_deck_model.h", source)
	shutil.copy(ROOT / "port/linux/include/halo_port_limits.h", source)
	shutil.copy(ROOT / "port/linux/include/halo_port_capacity.h", source)
	shutil.copy(ROOT / "port/linux/include/halo_port_features.h", source)
	shutil.copy(ROOT / "port/linux/include/halo_console_memory.h", source)
	shutil.copy(ROOT / "port/linux/include/halo_console_features.h", source)
	shutil.copy(ROOT / "port/linux/include/server_bots_hooks.h", source)
	(source / "platform.h").write_text(STUB_PLATFORM)
	(source / "posix.h").write_text(STUB_POSIX)
	(source / "SDL3/SDL.h").write_text(STUB_SDL)
	program = directory / f"port_config_test_{kind}"
	# (a build's rows without the lists only some builds use: unused there)
	extra = ["-DSETTINGS_ROWS_TEST", "-DHALO_GUIDE", "-Wno-unused-const-variable", str(source / "settings_rows.c"),
		str(ROOT / "tools/tests/settings_rows_test.c")] if rows else []
	subprocess.run([cc, "-std=c11", "-D_DEFAULT_SOURCE", "-D_DARWIN_C_SOURCE", "-Wall", "-Werror", "-g",
		"-DHALO_PORT_CONFIG_TEST", *DEFINES[kind], "-I", str(source), "-I", str(ROOT / "port/third_party/tomlc17"),
		str(source / "port_config.c"), str(ROOT / "tools/tests/port_config_test.c"),
		str(ROOT / "port/third_party/tomlc17/tomlc17.c"), *extra, "-lpthread", "-o", str(program)],
		check=True)
	return program


class Case:
	def __init__(self, program, directory):
		self.program = program
		self.folder = directory
		self.folder.mkdir(parents=True, exist_ok=True)
		self.path = self.folder / "config.toml"

	def run(self, *arguments, environment_extra=None):
		environment = {key: value for key, value in os.environ.items()
			if not key.startswith("HALO_") and key != "APPIMAGE"}
		environment["PORT_CONFIG_TEST_FOLDER"] = str(self.folder)
		environment["HALO_DATA_ROOT"] = str(self.folder)
		environment.update(environment_extra or {})
		result = subprocess.run([str(self.program), *arguments], capture_output=True, text=True,
			env=environment, check=True, cwd=self.folder)
		values = dict(re.findall(r"^([a-z_]+\.[a-z_0-9]+)=(.*)$", result.stdout, re.M))
		return values, result.stdout

	def get(self, *names):
		return self.run("get", *names)

	def text(self):
		return self.path.read_text()


def value_lines(text, key):
	"""The file's lines "key = ..." and "# key = ..." for a key."""
	values = re.findall(rf"^\s*{key}\s*=.*$", text, re.M)
	commented = re.findall(rf"^\s*#\s*{key}\s*=.*$", text, re.M)
	return values, commented


def check(condition, message):
	if not condition:
		raise AssertionError(message)


def pending(case):
	"""The count of changes the player would be asked about, and their words."""
	_, output = case.run("pending")
	return int(re.search(r"^pending=(\d+)$", output, re.M).group(1)), output


def new_value(name, defaults):
	return NEW.get(name) or defaults[name]


def old_value_text(name):
	return OLD[name] if OLD[name].isdigit() or OLD[name] in ("true", "false") else f'"{OLD[name]}"'


# the whole file a dedicated server wrote before it left out the game's
# settings it has no use for (main makes it): every section of a Linux
# game's, at the server's defaults
OLD_SERVER_FILE = None
OLD_SERVER_DEFAULTS = {"anti_aliasing": '"off"', "shadow_resolution": "128", "tunnel_port": "0",
	"start_with_one_player": "false"}

# the settings a dedicated server's new file has (a few of each section), and
# the game's it leaves out
SERVER_WRITTEN = ["game.bomb_spawns", "game.downloaded_maps", "network.tunnel_port", "network.browser_url",
	"network.events_token", "network.announce", "network.address", "network.host_cheats",
	"network.host_console_objects", "paths.data", "paths.saves",
	"debug.log_addresses", "debug.network_latency"]
SERVER_LEFT_OUT = ["display.vsync", "display.interpolation", "display.anti_aliasing", "display.shadow_resolution", "audio.volume",
	"input.mouse_sensitivity", "controls.move_forward", "chat.enabled", "game.start_with_one_player",
	"game.language", "network.chat", "network.team_change", "network.copy_to_clipboard", "launcher.show_at_start",
	"update.auto", "discord.presence", "crash_reports.upload", "debug.null_renderer", "debug.gpu_stats",
	"display.player_names", "display.follow_camera"]
SERVER_SECTIONS = ["game", "network", "paths", "debug"]


def make_old_server_file(program, directory):
	"""OLD_SERVER_FILE, from a Linux game's new file (program, desktop32)."""
	case = Case(program, directory / "old_server")
	case.get("display.vsync")
	text = case.text()
	for key, value in OLD_SERVER_DEFAULTS.items():
		text = re.sub(rf"^# {key} = .*$", f"# {key} = {value}", text, flags=re.M)
	return text


def fresh_file(case, kind):
	"""The file a test starts from: a new one, but for the server the whole
	file an earlier server wrote (OLD_SERVER_FILE), the one a running server
	has, for the tests of the game's sections"""
	case.get("display.vsync")
	if kind == "server":
		case.path.write_text(OLD_SERVER_FILE)
	return case.text()


# the settings an older release wrote in every file that this one reads
# from an older file alone (_platform_old): audio.spatial's two, until v0.9.3
RETIRED = {"audio.hrtf": None, "audio.reverb": "true"}


def with_retired_lines(text, defaults):
	"""text as an older release wrote it: the retired settings' lines,
	commented out at that release's defaults, at the top of their section
	(a new file has none)"""
	for name, value in RETIRED.items():
		section, key = name.split(".", 1)
		if f"\n[{section}]\n" not in text or re.search(rf"^#? ?{key} = ", text, re.M):
			continue
		value = value or (f'"{defaults[name]}"' if name in defaults else None)
		if value:
			text = text.replace(f"\n[{section}]\n", f"\n[{section}]\n# {key} = {value}\n", 1)
	return text


def previous_release_file(case, kind):
	"""A file as the previous release wrote it: every setting commented out,
	at that release's defaults."""
	text = with_retired_lines(fresh_file(case, kind), DEFAULTS.get(kind, {}))
	for name in CHANGED["android" if kind == "server" else kind]:
		key = name.split(".")[1]
		text = re.sub(rf"^# {key} = .*$", f"# {key} = {old_value_text(name)}", text, flags=re.M)
	case.path.write_text(text)
	return text


def test_unique_settings(program, directory, defaults, kind):
	"""no setting, and no environment variable, is named twice in a kind of
	build's table: a second entry would never be read (the first is found),
	and the setting it shadows would read the wrong type"""
	case = Case(program, directory / "unique")
	_, output = case.run("duplicates")
	check("duplicates=none" in output, f"named twice: {output.strip()}")


def test_new_file(program, directory, defaults, kind):
	case = Case(program, directory / "new")
	values, _ = case.get(*defaults)
	for name, expected in defaults.items():
		check(values[name] == expected, f"new file: {name} is {values[name]}, not {expected}")
	text = case.text()
	check("config_version = " in text, "new file: no config_version")
	for name, expected in defaults.items():
		key = name.split(".")[1]
		lines, commented = value_lines(text, key)
		# (a retired one, read from an older file alone, is in no new file)
		if name in RETIRED:
			check(not lines and not commented, f"new file: {key} is in a new file: {lines} {commented}")
			continue
		# (the server's file has only the settings it reads: test_server_file)
		if kind == "server" and name in SERVER_LEFT_OUT:
			check(not lines and not commented, f"new file: {key} is in the server's file: {lines} {commented}")
			continue
		check(not lines and len(commented) == 1, f"new file: {key} is not commented out once: {lines} {commented}")
	# (a new file is not asked about anything, then or on the next start)
	check(pending(case)[0] == 0, "new file: something to ask about")
	before = case.text()
	case.get("display.vsync")
	check(case.text() == before and pending(case)[0] == 0, "new file: changed or asked on the next start")


def test_previous_release_file(program, directory, defaults, kind):
	"""The question: the previous release's file keeps its old values and
	stays as it is until the player answers, then once for all."""
	changed = CHANGED[kind]
	names = list(changed) or ["display.vsync"]
	for answer in ("keep", "new"):
		case = Case(program, directory / f"previous_{answer}")
		written = previous_release_file(case, kind)
		values, _ = case.get(*names)
		for name in changed:
			check(values[name] == OLD[name], f"previous/{answer}: {name} is {values[name]} before the answer")
		check(case.text() == written, f"previous/{answer}: the file changed before the answer")
		count, output = pending(case)
		check(count == len(changed), f"previous/{answer}: {count} changes, not {len(changed)}: {output}")
		if "display.anti_aliasing" in changed:
			check("Smoother edges with MSAA 2X" in output, f"previous/{answer}: no words for anti-aliasing")
		if "display.shadow_resolution" in changed:
			check("Sharper shadows at 256" in output, f"previous/{answer}: no words for shadows")
		if not changed:
			continue
		case.run("answer", answer)
		text = case.text()
		check(re.search(rf"^defaults_answered = {GENERATION}$", text, re.M), f"previous/{answer}: the answer is not written")
		if "audio.hrtf" in changed:
			check("Headphone 3D on, as the original Xbox did" in output, f"previous/{answer}: no words for Headphone 3D")
		# (asked once: a restart finds nothing, and changes nothing)
		check(pending(case)[0] == 0, f"previous/{answer}: asked again")
		values, _ = case.get(*names)
		before = case.text()
		case.get("display.vsync")
		check(case.text() == before, f"previous/{answer}: the file changed on the next start")
		for name in changed:
			key = name.split(".")[1]
			lines, commented = value_lines(text, key)
			if answer == "keep":
				check(values[name] == OLD[name], f"previous/keep: {name} is {values[name]}, not {OLD[name]}")
				check(lines == [f"{key} = {old_value_text(name)}"], f"previous/keep: {key} not pinned: {lines}")
			else:
				check(values[name] == new_value(name, defaults), f"previous/new: {name} is {values[name]}")
				check(not lines and commented == [f"# {key} = " + (f'"{values[name]}"' if not (values[name].isdigit() or values[name] in ("true", "false")) else values[name])],
					f"previous/new: {key}: {lines} {commented}")


def test_answered_earlier(program, directory, defaults, kind):
	"""A file answered at the third question (defaults_answered = 3): asked
	about the later changes only (Headphone 3D, no names above heads), and a
	value kept then stays whatever the answer now. A Headphone 3D the player
	set themselves, on, off or auto, is never asked about nor changed."""
	latest = [name for name in FOURTH + FIFTH + LATEST if name in CHANGED[kind]]
	if not latest:
		return
	for answer in ("keep", "new"):
		case = Case(program, directory / f"earlier_{answer}")
		written = previous_release_file(case, kind)
		# (kept at the question before: shadows written at 128; the menus left
		# to follow, as "use the new settings" did)
		written = written.replace("# shadow_resolution = 128", "shadow_resolution = 128")
		written = re.sub(r"^# menus = .*$", '# menus = "chupathingy"', written, flags=re.M)
		written = re.sub(r"^# anti_aliasing = .*$", f'# anti_aliasing = "{defaults.get("display.anti_aliasing", "off")}"',
			written, flags=re.M)
		written = re.sub(r"^# buffer_frames = .*$", f'# buffer_frames = {defaults.get("audio.buffer_frames", "512")}',
			written, flags=re.M)
		written = re.sub(r"^# tunnel_port = .*$", f'# tunnel_port = {defaults.get("network.tunnel_port", "0")}',
			written, flags=re.M)
		written = re.sub(r"^# start_with_one_player = .*$",
			f'# start_with_one_player = {defaults.get("game.start_with_one_player", "false")}', written, flags=re.M)
		written = re.sub(r"^# defaults_answered = .*$", "defaults_answered = 3", written, flags=re.M)
		case.path.write_text(written)
		hrtf = "audio.hrtf" in latest
		names = "display.player_names" in latest
		values, _ = case.get("audio.hrtf", "display.shadow_resolution")
		check(values["audio.hrtf"] == "off", f"earlier/{answer}: audio.hrtf is {values['audio.hrtf']} before the answer")
		check(case.text() == written, f"earlier/{answer}: the file changed before the answer")
		count, output = pending(case)
		check(count == len(latest), f"earlier/{answer}: {count} changes, not {len(latest)}: {output}")
		check(("Headphone 3D on, as the original Xbox did" in output) == hrtf, f"earlier/{answer}: words for Headphone 3D")
		check(("No names above heads, as on the Xbox" in output) == names, f"earlier/{answer}: words for names above heads")
		check("No follow camera while you wait to respawn" in output, f"earlier/{answer}: no words for the follow camera")
		check("No team changes in games you host" in output, f"earlier/{answer}: no words for team changes")
		# (the words asked, after the log's lines: "The Chupathingy menus" is
		# the first question's)
		asked = output[output.find("pending="):]
		check("Sharper shadows" not in asked and "Chupathingy menus" not in asked and "A fixed port" not in asked and
			"Start a game you host alone" not in asked,
			f"earlier/{answer}: asked again: {output}")
		case.run("answer", answer)
		values, _ = case.get("audio.hrtf", "display.shadow_resolution")
		check(values["audio.hrtf"] == ("off" if answer == "keep" or not hrtf else "on"), f"earlier/{answer}: audio.hrtf {values}")
		check(values["display.shadow_resolution"] == "128", f"earlier/{answer}: the kept shadows changed: {values}")
		text = case.text()
		check(re.search(rf"^defaults_answered = {GENERATION}$", text, re.M), f"earlier/{answer}: the answer is not written")
		lines, _ = value_lines(text, "hrtf")
		check(lines == (['hrtf = "off"'] if answer == "keep" and hrtf else []), f"earlier/{answer}: hrtf lines {lines}")
		for name, old in (("display.player_names", "all"), ("display.follow_camera", "long_waits"), ("network.team_change", "balanced")):
			if name not in latest:
				continue
			key = name.split(".")[1]
			values, _ = case.get(name)
			check(values[name] == (old if answer == "keep" else DEFAULTS[kind][name]), f"earlier/{answer}: {name} {values}")
			lines, _ = value_lines(text, key)
			check(lines == ([f'{key} = "{old}"'] if answer == "keep" else []), f"earlier/{answer}: {key} lines {lines}")
		check(pending(case)[0] == 0, f"earlier/{answer}: asked again")
	for chosen in ("off", "on", "auto"):
		case = Case(program, directory / f"earlier_chosen_{chosen}")
		case.path.write_text(f'config_version = 2\n\n[audio]\nhrtf = "{chosen}"\n')
		count, output = pending(case)
		check("Headphone 3D" not in output, f"chosen {chosen}: asked about Headphone 3D: {output}")
		values, _ = case.get("audio.hrtf")
		check(values["audio.hrtf"] == chosen, f"chosen {chosen}: audio.hrtf is {values['audio.hrtf']}")
		check(f'hrtf = "{chosen}"' in case.text(), f"chosen {chosen}: the player's value left the file")


def test_answered_first_question(program, directory, defaults, kind):
	"""A file answered for v0.8.0's question (defaults_answered = 1): asked
	about the later changes alone (the hosting port, starting alone, Headphone
	3D), once; its other settings stay as they are."""
	changed = [name for name in CHANGED[kind] if name in SECOND + THIRD + FOURTH + FIFTH + LATEST]
	if not changed:
		return
	for answer in ("keep", "new"):
		case = Case(program, directory / f"answered_{answer}")
		text = previous_release_file(case, kind)
		text = re.sub(r"^# defaults_answered = .*$", "defaults_answered = 1", text, flags=re.M)
		case.path.write_text(text)
		count, output = pending(case)
		check(count == len(changed), f"answered/{answer}: {count} changes, not {len(changed)}: {output}")
		# (a console's build keeps its random port)
		port = "network.tunnel_port" in changed
		check(("A fixed port for hosting: UDP 2302" in output) == port, f"answered/{answer}: words for the port: {output}")
		check("Sharper shadows" not in output, f"answered/{answer}: asked about v0.8.0's changes again")
		if "audio.hrtf" in changed:
			check("Headphone 3D on, as the original Xbox did" in output, f"answered/{answer}: no words for Headphone 3D")
		values, _ = case.get("network.tunnel_port", "display.shadow_resolution")
		check(values["network.tunnel_port"] == "0" or not port, f"answered/{answer}: the port is {values['network.tunnel_port']} before the answer")
		# (v0.8.0's changes were answered: they follow the defaults, as before)
		shadows = defaults["display.shadow_resolution"]
		check(values["display.shadow_resolution"] == shadows, f"answered/{answer}: shadows are {values['display.shadow_resolution']}")
		values, _ = case.get("game.start_with_one_player")
		check(values["game.start_with_one_player"] == "false", f"answered/{answer}: starting alone is on before the answer")
		check("Start a game you host alone" in output, f"answered/{answer}: no words for starting alone: {output}")
		case.run("answer", answer)
		text = case.text()
		check(re.search(rf"^defaults_answered = {GENERATION}$", text, re.M), f"answered/{answer}: the answer is not written")
		check(pending(case)[0] == 0, f"answered/{answer}: asked again")
		values, _ = case.get("game.start_with_one_player")
		alone = "false" if answer == "keep" else "true"
		check(values["game.start_with_one_player"] == alone, f"answered/{answer}: starting alone is {values}")
		values, _ = case.get("network.tunnel_port", "display.shadow_resolution")
		lines, commented = value_lines(case.text(), "tunnel_port")
		check(values["display.shadow_resolution"] == shadows, f"answered/{answer}: shadows changed after the answer")
		if not port:
			continue
		if answer == "keep":
			check(values["network.tunnel_port"] == "0" and lines == ["tunnel_port = 0"],
				f"answered/keep: the port is {values['network.tunnel_port']}: {lines}")
		else:
			check(values["network.tunnel_port"] == "2302" and not lines and commented == ["# tunnel_port = 2302"],
				f"answered/new: the port is {values['network.tunnel_port']}: {lines} {commented}")


def test_start_alone(program, directory, defaults, kind):
	"""Starting a hosted game alone (game.start_with_one_player): on for a new
	file (not the server), asked about once for a file that had it off, kept
	off by a player who wrote false (the older debug.solo_game:
	test_retired_setting)."""
	if "game.start_with_one_player" not in CHANGED[kind]:
		case = Case(program, directory / "alone_server")
		values, _ = case.get("game.start_with_one_player")
		check(values["game.start_with_one_player"] == "false", f"alone/server: {values}")
		values, _ = case.run("get", "game.start_with_one_player", environment_extra={"HALO_START_WITH_ONE_PLAYER": "true"})
		check(values["game.start_with_one_player"] == "true", f"alone/server: the environment is ignored: {values}")
		return
	# a file answered for the second question: this one is asked, with the
	# later ones (Headphone 3D)
	later = [name for name in CHANGED[kind] if name in THIRD + FOURTH + FIFTH + LATEST]
	for answer in ("keep", "new"):
		case = Case(program, directory / f"alone_{answer}")
		text = previous_release_file(case, kind)
		text = re.sub(r"^# defaults_answered = .*$", "defaults_answered = 2", text, flags=re.M)
		text = re.sub(r"^# tunnel_port = .*$", "tunnel_port = 2302", text, flags=re.M)
		case.path.write_text(text)
		count, output = pending(case)
		check(count == len(later) and "Start a game you host alone" in output, f"alone/{answer}: {count} {output}")
		check("A fixed port" not in output, f"alone/{answer}: asked about the port again")
		case.run("answer", answer)
		values, _ = case.get("game.start_with_one_player")
		lines, commented = value_lines(case.text(), "start_with_one_player")
		if answer == "keep":
			check(values["game.start_with_one_player"] == "false" and lines == ["start_with_one_player = false"],
				f"alone/keep: {values} {lines}")
		else:
			check(values["game.start_with_one_player"] == "true" and not lines and commented == ["# start_with_one_player = true"],
				f"alone/new: {values} {lines} {commented}")
	# a player who wrote false chose it: not asked, and kept
	case = Case(program, directory / "alone_chosen")
	text = previous_release_file(case, kind)
	text = re.sub(r"^# start_with_one_player = .*$", "start_with_one_player = false", text, flags=re.M)
	case.path.write_text(text)
	check("Start a game you host alone" not in pending(case)[1], "alone/chosen: asked about a chosen false")
	values, _ = case.get("game.start_with_one_player")
	check(values["game.start_with_one_player"] == "false", f"alone/chosen: {values}")


def test_chosen_port_kept(program, directory, defaults, kind):
	"""A port the player chose, 0 too (a line without its #, as the Settings
	menu writes it), is theirs: not asked about, and kept."""
	if "network.tunnel_port" not in CHANGED[kind]:
		return
	for chosen in ("0", "2310"):
		case = Case(program, directory / f"chosen_{chosen}")
		text = previous_release_file(case, kind)
		text = re.sub(r"^# tunnel_port = .*$", f"tunnel_port = {chosen}", text, flags=re.M)
		case.path.write_text(text)
		count, output = pending(case)
		check("A fixed port for hosting" not in output, f"chosen {chosen}: asked about the port: {output}")
		values, _ = case.get("network.tunnel_port")
		check(values["network.tunnel_port"] == chosen, f"chosen {chosen}: the port is {values['network.tunnel_port']}")
		case.run("answer", "new")
		values, _ = case.get("network.tunnel_port")
		check(values["network.tunnel_port"] == chosen, f"chosen {chosen}: the port changed to {values['network.tunnel_port']}")


def test_file_without_the_settings(program, directory, defaults, kind):
	"""A file from before the settings existed: they were at the old
	defaults; asked about, and the file is left alone until answered."""
	changed = CHANGED[kind]
	if not changed:
		return
	case = Case(program, directory / "without")
	case.path.write_text("config_version = 2\n\n[display]\nfullscreen = false\n")
	values, _ = case.get(*changed)
	for name in changed:
		check(values[name] == OLD[name], f"without: {name} is {values[name]}")
		lines, commented = value_lines(case.text(), name.split(".")[1])
		check(not lines and not commented, f"without: {name} was added before the answer: {lines} {commented}")
	check(pending(case)[0] == len(changed), "without: not asked about every change")
	case.run("answer", "keep")
	values, _ = case.get(*changed)
	check(all(values[name] == OLD[name] for name in changed), f"without: keep: {values}")
	check(pending(case)[0] == 0, "without: asked again")
	check("fullscreen = false" in case.text(), "without: the player's fullscreen was lost")


def test_readded_by_older_version(program, directory, defaults, kind):
	"""The owner's case: a config_version 2 file that a build from before
	config_version then ran on, adding every setting again as a value. It is
	left alone until the player answers: use the new settings takes the
	values out, keep mine leaves them."""
	changed = CHANGED[kind]
	for answer in ("new", "keep"):
		case = Case(program, directory / f"readded_{answer}")
		text = with_retired_lines(fresh_file(case, kind), defaults)
		# what that older build appends to [display]: its default (the old one
		# for each setting this version changed) and one the player chose
		old = {"shadow_resolution": "128", "anti_aliasing": "\"off\"", "interpolation": "true", "vsync": "true",
			"high_res_hud": "false"}
		block = "".join(f"\n# An older version's comment for {key}.\n# (for one run: HALO_X=<value>)\n{key} = {value}\n"
			for key, value in old.items())
		# (at the end of [display], before the next section's header)
		audio = text.index("\n[", text.index("\n[display]") + 1)
		text = text[:audio].rstrip("\n") + "\n" + block + text[audio:]
		case.path.write_text(text)
		values, _ = case.get("display.shadow_resolution", "display.anti_aliasing", "display.interpolation",
			"display.vsync", "display.high_res_hud")
		check(values["display.shadow_resolution"] == "128", f"readded: shadow_resolution is {values['display.shadow_resolution']}")
		check(values["display.anti_aliasing"] == "off", f"readded: anti_aliasing is {values['display.anti_aliasing']}")
		check(values["display.high_res_hud"] == "false", "readded: the player's high_res_hud = false was lost")
		check(case.text() == text, f"readded/{answer}: the file changed before the answer")
		count, _ = pending(case)
		wanted = len([name for name in changed if name in ("display.shadow_resolution", "display.anti_aliasing")])
		# (the menus and Android's buffer were not added as values here)
		check(count == wanted, f"readded/{answer}: {count} changes, not {wanted}")
		if not wanted:
			continue
		case.run("answer", answer)
		values, _ = case.get("display.shadow_resolution", "display.anti_aliasing", "display.high_res_hud")
		check(values["display.high_res_hud"] == "false", f"readded/{answer}: high_res_hud lost")
		text = case.text()
		for key in ("shadow_resolution", "anti_aliasing"):
			lines, commented = value_lines(text, key)
			if answer == "new":
				check(not lines and len(commented) == 1, f"readded/new: {key}: {lines} {commented}")
				check(f"An older version's comment for {key}." not in text, f"readded/new: {key}'s added comment stayed")
			else:
				check(len(lines) == 1, f"readded/keep: {key}: {lines}")
		if answer == "new":
			check(values["display.shadow_resolution"] == defaults["display.shadow_resolution"],
				f"readded/new: shadow_resolution stayed {values['display.shadow_resolution']}")
			check(values["display.anti_aliasing"] == defaults["display.anti_aliasing"],
				f"readded/new: anti_aliasing stayed {values['display.anti_aliasing']}")
			lines, commented = value_lines(text, "vsync")
			check(not lines and len(commented) == 1, f"readded/new: vsync: {lines} {commented}")
			# (display.interpolation, read for older files and never written:
			# its line stays as it is)
			lines, _ = value_lines(text, "interpolation")
			check(lines == ["interpolation = true"], f"readded/new: interpolation: {lines}")
		else:
			check(values["display.shadow_resolution"] == "128" and values["display.anti_aliasing"] == "off",
				"readded/keep: the old values were lost")
		lines, _ = value_lines(text, "high_res_hud")
		check(lines == ["high_res_hud = false"], f"readded/{answer}: high_res_hud: {lines}")
		# (nothing more to do the second time)
		check(pending(case)[0] == 0, f"readded/{answer}: asked again")
		before = case.text()
		case.get("display.vsync")
		check(case.text() == before, f"readded/{answer}: the file changed again on the next start")


def test_before_config_version(program, directory, defaults, kind):
	"""A file from before config_version: every setting a value. Those at
	this version's default are commented out; an earlier default is kept,
	being possibly the player's choice (existing players keep their
	settings: the new defaults are for new files)."""
	case = Case(program, directory / "version1")
	text = with_retired_lines(fresh_file(case, kind), defaults)
	# every commented-out setting as a value, the way version 1 wrote them,
	# at the old defaults for those this version changed
	old = {"shadow_resolution": "128", "anti_aliasing": "\"off\""}
	text = re.sub(r"^config_version = \d+\n", "", text, flags=re.M)
	text = text.replace("# The layout of this file, for the game: leave it.\n", "")

	def value(match):
		key = match.group(1)
		return f"{key} = {old.get(key, match.group(2))}"
	text = re.sub(r"^# ([a-z_0-9]+) = (.*)$", value, text, flags=re.M)
	text = text.replace("volume = 1.0", "volume = 0.5", 1)
	case.path.write_text(text)
	values, _ = case.get("display.shadow_resolution", "display.anti_aliasing", "audio.volume")
	check(values["display.shadow_resolution"] == "128", f"version 1: shadow_resolution {values['display.shadow_resolution']}")
	check(values["display.anti_aliasing"] == "off", f"version 1: anti_aliasing {values['display.anti_aliasing']}")
	check(values["audio.volume"] == "0.5", "version 1: the player's audio.volume was lost")
	text = case.text()
	check("config_version = 2" in text, "version 1: no config_version written")
	# (values the player may have chosen are theirs: nothing to ask about)
	check(pending(case)[0] == 0, "version 1: asked about values the file holds")
	lines, commented = value_lines(text, "vsync")
	check(not lines and len(commented) == 1, f"version 1: vsync, at its default, is not commented out: {lines} {commented}")


def test_renamed_setting(program, directory, defaults, kind):
	"""A setting under its older name (config_renamed in port_config.c):
	display.loading_screen_min_seconds, until v0.8.0b. A value the player
	chose goes on under the new name, display.loading_screen_campaign_seconds,
	and the multiplayer one starts at its default; a line only commented out
	is taken out, and the new settings are at their defaults; a value already
	under the new name is the one kept. Each time the old name's lines are
	gone, and the next start changes nothing."""
	old_block = ("\n# Keep the original loading screen up for at least this many seconds\n"
		"# when a level loads (up to 30); 0 for no wait.\n"
		"# (for one run: HALO_LOADING_SCREEN_MIN_SECONDS=<value>)\n")
	names = ("display.loading_screen", "display.loading_screen_campaign_seconds",
		"display.loading_screen_multiplayer_seconds")
	cases = {
		"chosen": (old_block + "loading_screen_min_seconds = 8\n", 8.0, ["loading_screen_campaign_seconds = 8"]),
		"commented": (old_block + "# loading_screen_min_seconds = 0.0\n", 0.0, []),
		"both": (old_block + "loading_screen_min_seconds = 8\n\nloading_screen_campaign_seconds = 3.0\n", 3.0,
			["loading_screen_campaign_seconds = 3.0"]),
	}
	for name, (lines, campaign, campaign_lines) in cases.items():
		case = Case(program, directory / f"renamed_{name}")
		text = fresh_file(case, kind)
		# (the file as 0.8.0 had it: the new settings not there yet, the old one)
		for key in ("loading_screen", "loading_screen_campaign_seconds", "loading_screen_multiplayer_seconds"):
			text = re.sub(rf"\n(# [^\n]*\n)*# {key} = [^\n]*\n", "\n", text)
		text = text.replace("\n[display]\n", "\n[display]\n" + lines, 1)
		case.path.write_text(text)
		values, output = case.get(*names)
		check(values["display.loading_screen"] == "true", f"renamed/{name}: loading_screen is {values}")
		check(float(values["display.loading_screen_campaign_seconds"]) == campaign,
			f"renamed/{name}: campaign is {values['display.loading_screen_campaign_seconds']}, not {campaign}")
		check(float(values["display.loading_screen_multiplayer_seconds"]) == 4.0,
			f"renamed/{name}: multiplayer is {values['display.loading_screen_multiplayer_seconds']}")
		check("unknown setting" not in output, f"renamed/{name}: the old name is reported: {output}")
		text = case.text()
		check("loading_screen_min_seconds" not in text, f"renamed/{name}: the old name's lines stay")
		# (the new settings are added to the file commented out, but not to
		# the server's: it leaves the display out)
		added = 0 if kind == "server" else 1
		values_lines, commented = value_lines(text, "loading_screen_campaign_seconds")
		values_lines = [line.strip() for line in values_lines]
		check(values_lines == campaign_lines and len(commented) == (0 if campaign_lines else added),
			f"renamed/{name}: campaign's lines are {values_lines} {commented}")
		# (the player's own line under the new name stays as they wrote it)
		help_count = 0 if name == "both" else 1 if name == "chosen" else added
		check(text.count("The shortest time the loading screen stays up for a campaign level") == help_count,
			f"renamed/{name}: campaign's help text is not there {help_count} times")
		values_lines, commented = value_lines(text, "loading_screen_multiplayer_seconds")
		check(not values_lines and len(commented) == added,
			f"renamed/{name}: multiplayer's lines are {values_lines} {commented}")
		before = text
		case.get(*names)
		check(case.text() == before, f"renamed/{name}: the file changed on the next start")


def test_retired_setting(program, directory, defaults, kind):
	"""A retired setting (config_renamed in port_config.c): debug.solo_game,
	whose job game.start_with_one_player does. An older file that has it
	loads without a word about an unknown setting. A true carries over to
	game.start_with_one_player once, in [game], even over a false there, as
	either one being true started the game alone; a false (its default) is
	only taken out. The old name's lines, its help text too, are gone after
	the first start, and the next start changes nothing. Its environment
	variable, HALO_SOLO_GAME, still turns the new setting on."""
	alone = defaults["game.start_with_one_player"]
	old_block = ("\n# Old name for game.start_with_one_player.\n"
		"# (for one run: HALO_SOLO_GAME=1 makes it true)\n")
	cases = {
		# (the solo_game line, the start_with_one_player line, the value after,
		# and the [game] line the file has after)
		"true": ("solo_game = true\n", None, "true", "start_with_one_player = true"),
		"true_over_false": ("solo_game = true\n", "start_with_one_player = false", "true",
			"start_with_one_player = true"),
		"false": ("solo_game = false\n", None, alone, None),
		"commented": ("# solo_game = false\n", None, alone, None),
	}
	for name, (old_line, new_line, expected, game_line) in cases.items():
		case = Case(program, directory / f"retired_{name}")
		text = fresh_file(case, kind)
		# (the file as a version with the old setting wrote it)
		text = text.replace("\n[debug]\n", "\n[debug]\n" + old_block + old_line, 1)
		if new_line:
			text = re.sub(r"^# start_with_one_player = .*$", new_line, text, flags=re.M)
		case.path.write_text(text)
		values, output = case.get("game.start_with_one_player")
		check(values["game.start_with_one_player"] == expected,
			f"retired/{name}: start_with_one_player is {values}, not {expected}")
		check("unknown setting" not in output and "cannot be read" not in output, f"retired/{name}: {output}")
		text = case.text()
		check("solo_game" not in text and "HALO_SOLO_GAME" not in text, f"retired/{name}: the old lines stay")
		lines, commented = value_lines(text, "start_with_one_player")
		lines = [line.strip() for line in lines]
		if game_line:
			check(lines == [game_line] and not commented, f"retired/{name}: {lines} {commented}")
			game = text[text.index("\n[game]\n"):]
			game = game[:game.index("\n[", 1)]
			check(game_line in game, f"retired/{name}: the value is not in [game]")
		else:
			check(not lines and len(commented) == 1, f"retired/{name}: {lines} {commented}")
		before = text
		case.get("game.start_with_one_player")
		check(case.text() == before, f"retired/{name}: the file changed on the next start")
	# (the environment variable, over the file's false and the server's default)
	case = Case(program, directory / "retired_environment")
	case.path.write_text("config_version = 2\n\n[game]\nstart_with_one_player = false\n")
	values, _ = case.run("get", "game.start_with_one_player", environment_extra={"HALO_SOLO_GAME": "true"})
	check(values["game.start_with_one_player"] == "true", f"retired/environment: {values}")
	values, _ = case.run("get", "game.start_with_one_player", environment_extra={"HALO_SOLO_GAME": "0"})
	check(values["game.start_with_one_player"] == "false", f"retired/environment 0: {values}")


def test_share_profile_retired(program, directory, defaults, kind):
	"""network.share_profile, retired with nothing in its place (config_renamed
	in port_config.c, #4768): a signed-in player always shows who they are in
	a game, and SHARE MY PROFILE is the site's (Delta Profile > Privacy). A new
	file does not list it; an older one that has it, on or off, loads without
	a word about an unknown setting and loses its lines (help text too) once;
	its environment variable is not a setting any more."""
	text = fresh_file(Case(program, directory / "share_profile_new"), kind)
	check("share_profile" not in text and "HALO_NET_SHARE_PROFILE" not in text,
		"share_profile: a new file lists it")
	old_block = ("\n# SHARE MY PROFILE: send your verified Delta name and your player ID\n"
		"# to other Chupathingy players over Delta. false: they see your game\n"
		"# name.\n# (for one run: HALO_NET_SHARE_PROFILE)\n")
	for name, line in (("on", "share_profile = true\n"), ("off", "share_profile = false\n"),
			("commented", "# share_profile = false\n")):
		case = Case(program, directory / f"share_profile_{name}")
		text = fresh_file(case, kind)
		if "\n[network]\n" not in text:
			check(False, f"share_profile/{name}: no [network]")
			return
		case.path.write_text(text.replace("\n[network]\n", "\n[network]\n" + old_block + line, 1))
		_, output = case.get("game.start_with_one_player")
		check("unknown setting" not in output and "cannot be read" not in output, f"share_profile/{name}: {output}")
		after = case.text()
		check("share_profile" not in after and "SHARE MY PROFILE" not in after and "HALO_NET_SHARE_PROFILE" not in after,
			f"share_profile/{name}: the old lines stay")
		case.get("game.start_with_one_player")
		check(case.text() == after, f"share_profile/{name}: the file changed on the next start")


def test_delta_renamed(program, directory, defaults, kind):
	"""The Guide's settings, named DELTA's in v0.9.1 (config_renamed in
	port_config.c): a 0.9.0 file with controls.guide, controls.guide_button
	and a [guide] section loads without a word about an unknown setting or a
	question, each value the player chose goes on under its new name
	(controls.delta, controls.delta_button, delta.*), a value already under
	the new name is the one kept, a line only commented out is taken out, and
	the emptied [guide] section goes. The next start changes nothing. The old
	environment variables still work, under the new ones."""
	values, _ = Case(program, directory / "delta_probe").get("controls.delta")
	if "controls.delta" not in values:
		return
	moved = ("controls.delta_button", "delta.hold_back", "delta.pause_menu", "delta.notify_in_game")
	case = Case(program, directory / "delta_renamed")
	text = fresh_file(case, kind)
	# (the file as 0.9.0 wrote it: the new names not there yet)
	for key in ("delta", "delta_button", "hold_back", "pause_menu", "notify_in_game"):
		text = re.sub(rf"\n(# [^\n]*\n)*# {key} = [^\n]*\n", "", text)
	text = text.replace("\n[controls]\n", "\n[controls]\n"
		"\n# The key that opens and closes the Guide: F3 to F8.\n"
		"# (one run: HALO_KEY_GUIDE=<value>)\nguide = \"F5\"\n"
		"\n# Open the Guide with the controller's Guide button.\n"
		"# (one run: HALO_GUIDE_BUTTON=<value>)\nguide_button = false\n", 1)
	text = text.replace("\n[delta]\n", "\n[guide]\n"
		"# The Guide, which opens over the menus or a game (F3).\n"
		"\n# Open the Guide by holding Back for about half a second in the menus.\n"
		"# (one run: HALO_GUIDE_HOLD_BACK=<value>)\nhold_back = true\n"
		"\n# Put GUIDE in the pause menu, in every menu set.\n"
		"# (one run: HALO_GUIDE_PAUSE_MENU=<value>)\n# pause_menu = true\n"
		"\n# Show the Guide's notifications during a game.\n"
		"# (one run: HALO_GUIDE_NOTIFY_IN_GAME=<value>)\nnotify_in_game = true\n"
		"\n[delta]\n", 1)
	# (and one already under its new name, which is kept)
	text = re.sub(r"(\n\[delta\]\n(# [^\n]*\n)*)", r"\1\nnotify_in_game = false\n", text, count=1)
	check("[guide]" in text and "\nguide = " in text, "delta: the 0.9.0 file was not made")
	case.path.write_text(text)
	asked = pending(case)[0]
	values, output = case.get("controls.delta", *moved)
	expected = {"controls.delta": "F5", "controls.delta_button": "false", "delta.hold_back": "true",
		"delta.pause_menu": "true", "delta.notify_in_game": "false"}
	check(values == expected, f"delta: {values}, not {expected}")
	check("unknown setting" not in output and "cannot be read" not in output, f"delta: {output}")
	check(pending(case)[0] == asked, "delta: the rename asks a question")
	text = case.text()
	check("[guide]" not in text and "The Guide, which opens" not in text, "delta: [guide] stays")
	check(not re.search(r"^#?\s*guide(_button)?\s*=", text, re.M), "delta: the old controls lines stay")
	check("HALO_GUIDE" not in text and "HALO_KEY_GUIDE" not in text, "delta: the old help text stays")
	controls = text[text.index("\n[controls]\n"):]
	controls = controls[:controls.index("\n[", 1)]
	check(re.search(r'^delta = "F5"$', controls, re.M) and re.search(r"^delta_button = false$", controls, re.M),
		"delta: the keys are not in [controls]")
	delta = text[text.index("\n[delta]\n"):]
	delta = delta[:delta.index("\n[", 1)] if "\n[" in delta[1:] else delta
	check(re.search(r"^hold_back = true$", delta, re.M), "delta: hold_back is not in [delta]")
	check(re.findall(r"^notify_in_game = .*$", delta, re.M) == ["notify_in_game = false"],
		"delta: notify_in_game is not the new name's")
	check(len(value_lines(text, "pause_menu")[1]) == 1 and not value_lines(text, "pause_menu")[0],
		"delta: pause_menu is not commented out once")
	# (the moved value with its help text, and a blank line before each section)
	check(re.search(r"^# Open the Delta Guide by holding Back[^\n]*\n(# [^\n]*\n)*hold_back = true$", delta, re.M),
		"delta: hold_back has no help text")
	check(not re.search(r"[^\n]\n\[[a-z_]+\]$", text, re.M), "delta: a section without a blank line before it")
	before = text
	case.get("controls.delta")
	check(case.text() == before, "delta: the file changed on the next start")
	# (the old environment variables, and the new over the old)
	case = Case(program, directory / "delta_environment")
	values, _ = case.run("get", "controls.delta", "delta.hold_back", "debug.delta_row",
		environment_extra={"HALO_KEY_GUIDE": "F6", "HALO_GUIDE_HOLD_BACK": "true", "HALO_GUIDE_ROW": "2"})
	check(values["controls.delta"] == "F6" and values["delta.hold_back"] == "true" and values["debug.delta_row"] == "2",
		f"delta/environment: {values}")
	values, _ = case.run("get", "controls.delta", environment_extra={"HALO_KEY_GUIDE": "F6", "HALO_KEY_DELTA": "F7"})
	check(values["controls.delta"] == "F7", f"delta/environment both: {values}")


def test_interrupted_write(program, directory, defaults, kind):
	"""a write stopped part way (the process killed as the file grows past a
	limit, as a crash or a power loss stops it) leaves the old file whole:
	the text goes to config.toml.new, and only a finished one is renamed
	over config.toml; the next write takes the stray one's place"""
	# (a console on the shared GL layer still writes in place: its own
	# repository's SDL stand-ins have no SDL_RenamePath yet, port_config.c)
	if kind == "console":
		return
	case = Case(program, directory / "interrupted")
	fresh_file(case, kind)
	case.run("write", "network.tunnel_port", "2310")
	before = case.text()
	limit = len(before.encode()) // 2

	def small_files():
		resource.setrlimit(resource.RLIMIT_FSIZE, (limit, limit))

	environment = {key: value for key, value in os.environ.items()
		if not key.startswith("HALO_") and key != "APPIMAGE"}
	environment["PORT_CONFIG_TEST_FOLDER"] = str(case.folder)
	environment["HALO_DATA_ROOT"] = str(case.folder)
	result = subprocess.run([str(case.program), "write", "network.tunnel_port", "2320"], capture_output=True,
		env=environment, preexec_fn=small_files)
	check(result.returncode != 0, f"interrupted: the write was not stopped ({limit} bytes of {len(before)})")
	check(case.text() == before, "interrupted: config.toml changed by a write that did not finish")
	values, _ = case.get("network.tunnel_port")
	check(values["network.tunnel_port"] == "2310", f"interrupted: tunnel_port is {values['network.tunnel_port']}")
	values, _ = case.run("write", "network.tunnel_port", "2330")
	check(values["network.tunnel_port"] == "2330", f"after: tunnel_port is {values['network.tunnel_port']}")
	check(not (case.folder / "config.toml.new").exists(), "after: config.toml.new left beside the file")


def test_long_string_write(program, directory, defaults, kind):
	"""a string value is written whole, its quotes and backslashes escaped,
	however many it has (the longest taken, all quotes, twice as long in the
	file); a longer one is refused, said in the log, and the file stays as
	it was"""
	if kind not in ("desktop", "desktop32"):
		return
	case = Case(program, directory / "long_string")
	fresh_file(case, kind)
	longest = '"\\' * 128
	values, output = case.run("write", "display.window_size", longest)
	check("write failed" not in output, f"long string: the longest value was refused: {output[-200:]}")
	check(values["display.window_size"] == longest, "long string: the value read back differs")
	written, _ = value_lines(case.text(), "window_size")
	check(written == ['window_size = "' + longest.replace("\\", "\\\\").replace('"', '\\"') + '"'],
		f"long string: the file's line is {[line[:80] for line in written]}")
	values, _ = case.get("display.window_size", "display.vsync")
	check(values["display.window_size"] == longest, "long string: the value read again differs")
	before = case.text()
	for length in (257, 4000):
		values, output = case.run("write", "display.window_size", "x" * length)
		check("write failed" in output, f"too long ({length}): the value was taken")
		check(f"display.window_size not written: its value is {length} characters" in output,
			f"too long ({length}): nothing said in the log")
		check(case.text() == before, f"too long ({length}): config.toml changed")
		check(values["display.window_size"] == longest, f"too long ({length}): the value changed")


def test_layout(program, directory, defaults, kind):
	"""A new file's layout: the top block, each section once with its note,
	the everyday sections first, and the advanced ones ([debug], and
	[console] on a console) last, after the Advanced block. A setting a newer
	version adds to the section before that block goes above it."""
	case = Case(program, directory / "layout")
	case.get("display.vsync")
	text = case.text()
	title = "# Chupathingy server settings\n" if kind == "server" else "# Chupathingy settings\n"
	check(text.startswith(title), "layout: no top block")
	check("Halo settings" not in text, "layout: the old title")
	headers = re.findall(r"^\[([a-z_]+)\]$", text, re.M)
	check(len(headers) == len(set(headers)), f"layout: a section twice: {headers}")
	check(headers[0] == ("game" if kind == "server" else "display"), f"layout: {headers[0]} first")
	mark = text.find("\n# ---- Advanced")
	check(mark > 0 and text.count("# ---- Advanced") == 1, "layout: no Advanced block")
	advanced = re.findall(r"^\[([a-z_]+)\]$", text[mark:], re.M)
	check(advanced and set(advanced) <= {"debug", "console"} and "debug" in advanced,
		f"layout: after the Advanced block: {advanced}")
	check(not set(headers[:len(headers) - len(advanced)]) & {"debug", "console"},
		f"layout: an advanced section before the block: {headers}")
	# (each section's note, under its header, then a blank line)
	for header in headers:
		check(re.search(rf"^\[{header}\]\n# [^\n]+\n(# [^\n]+\n)*\n", text, re.M), f"layout: [{header}] has no note")
	# (the one-run lines, on the desktop: short and the same for each)
	if kind != "android":
		check("(for one run:" not in text, "layout: the old one-run lines")
		check(re.search(r"^# \(one run: HALO_[A-Z_0-9]+=<value>\)$", text, re.M), "layout: no one-run line")
		if kind != "server":
			check(re.search(r"^# \(one run: HALO_NO_VSYNC=1 turns it off\)$", text, re.M), "layout: vsync's one-run line")
	else:
		check("one run:" not in text, "layout: one-run lines on Android")
	# (every setting is in the file once, commented out at its default)
	key = "tunnel_port" if kind == "server" else "vsync"
	check(len(re.findall(rf"^# {key} = ", text, re.M)) == 1, f"layout: {key} not there once")
	# the last setting of the section before the Advanced block taken out, as
	# a file from before it: the next start writes it above the block
	before = text[:mark]
	last = list(re.finditer(r"\n\n(# [^\n]*\n)*# ([a-z_0-9]+) = [^\n]*\n", before))[-1]
	key = last.group(2)
	case.path.write_text(before[:last.start()] + "\n" + text[mark:])
	_, output = case.get("display.vsync")
	text = case.text()
	where = text.find(f"\n# {key} = ")
	check(0 < where < text.find("\n# ---- Advanced"), f"layout: {key} added after the Advanced block: {output}")
	check(text.count(f"\n# {key} = ") == 1, f"layout: {key} not there once")


def test_old_browser_address(program, directory, defaults, kind):
	"""The community site's first address, written out as the default by an
	earlier version, follows to stats.chupathingy.org (the same server); any
	other address is the player's and is kept."""
	case = Case(program, directory / "browser")
	values, _ = case.get("network.browser_url")
	check(values["network.browser_url"] == "https://stats.chupathingy.org", f"browser_url default {values}")
	case.path.write_text('config_version = 2\n\n[network]\nbrowser_url = "https://halo.milenko.org"\n')
	values, _ = case.get("network.browser_url")
	check(values["network.browser_url"] == "https://stats.chupathingy.org", f"old browser_url not followed: {values}")
	check("halo.milenko.org" not in case.text(), "old browser_url still in the file")
	check("game list" not in pending(case)[1] and "milenko" not in pending(case)[1], pending(case)[1])
	case.path.write_text('config_version = 2\n\n[network]\nbrowser_url = "https://lists.example.org"\n')
	values, _ = case.get("network.browser_url")
	check(values["network.browser_url"] == "https://lists.example.org", "custom browser_url lost")
	check('browser_url = "https://lists.example.org"' in case.text(), "custom browser_url not kept in the file")


def test_gearbox_menus_retired(program, directory, defaults, kind):
	"""The Gearbox menus are no longer a menu set: a file that chose them
	("gearbox", or the older "pc", in any case) is told once
	(config_menus_retired_pending, the main menu's note in guide.c), then has
	display.menus = "xbox" written, the menus it gets, and is not told
	again. The two menu sets left, and a file that leaves the setting
	alone, are never told. A build without the Guide, which has no note,
	writes "xbox" at the first start (config_retire_old_values)."""
	case = Case(program, directory / "menus_retired")
	if kind not in GUIDE_KINDS:
		fresh_file(case, kind)
		for chosen in ("gearbox", "pc", "Gearbox"):
			case.path.write_text(f'config_version = 2\n\n[display]\nmenus = "{chosen}"\n')
			told, values = (lambda output: (re.search(r"^menus_retired=(\d)$", output[1], re.M).group(1) == "1",
				output[0]))(case.run("menus_retired"))
			check(not told and values["display.menus"] == "xbox" and
				value_lines(case.text(), "menus")[0] == ['menus = "xbox"'], f"menus_retired/{kind}: {chosen}: {case.text()!r}")
		return

	def retired():
		values, output = case.run("menus_retired")
		return re.search(r"^menus_retired=(\d)$", output, re.M).group(1) == "1", values

	fresh_file(case, kind)
	check(not retired()[0], f"menus_retired/{kind}: a new file is told")
	for chosen in ("xbox", "chupathingy"):
		case.path.write_text(f'config_version = 2\n\n[display]\nmenus = "{chosen}"\n')
		check(not retired()[0], f"menus_retired/{kind}: {chosen} is told")
	for chosen in ("gearbox", "pc", "Gearbox"):
		case.path.write_text(f'config_version = 2\n\n[display]\nmenus = "{chosen}"\n')
		told, values = retired()
		check(told, f"menus_retired/{kind}: {chosen} is not told")
		check(chosen in case.text(), f"menus_retired/{kind}: {chosen} rewritten before the player was told")
		_, output = case.run("menus_retired_seen")
		check("menus_retired=0" in output, f"menus_retired/{kind}: {chosen} still told after: {output}")
		check(re.search(r'^menus = "xbox"$', case.text(), re.M) is not None,
			f"menus_retired/{kind}: {chosen} not written as xbox: {case.text()!r}")
		check(value_lines(case.text(), "menus")[0] == ['menus = "xbox"'],
			f"menus_retired/{kind}: {chosen} still in the file: {value_lines(case.text(), 'menus')}")
		told, values = retired()
		check(not told and values["display.menus"] == "xbox", f"menus_retired/{kind}: told again: {values}")


# (the builds with the Guide, halo_console_features.h's HALO_GUIDE: the
# game list's, not a console's nor the server's)
GUIDE_KINDS = ("desktop", "desktop_glow", "desktop32", "android", "steamlink")


def shafts_drawn(kind):
	"""whether the kind of build draws display.glow "shafts" (port_config.c's
	CONFIG_GLOW_SHAFTS_DRAWN, where modern_lighting.c has its real code: the
	desktop OpenGL renderer on Windows, Linux and FreeBSD, 32-bit and 64-bit;
	not the Mac's, OpenGL ES's, the GL-layer consoles' or the server's)"""
	return kind in ("desktop_glow", "desktop32") or (kind == "desktop" and sys.platform != "darwin")


def test_retired_values(program, directory, kind):
	"""The retired values are each written once as the value they were read
	as, at the first start, and said in the log (v0.9.3): display.ray_tracing
	"gi" as "ao", display.glow "shafts" as "on" where the sun's light shafts
	are not drawn (CONFIG_GLOW_SHAFTS_DRAWN), display.menus "gearbox" or "pc" as "xbox" on a build
	without the Guide, display.crosshair_position "centered" as "retail",
	display.loading_screen_min_seconds as
	display.loading_screen_campaign_seconds. Where the shafts are drawn, a
	file with "shafts" is asked once with the new defaults (generation 16):
	the new settings write "on", Keep mine nothing. The values are still
	read from the environment."""
	def kind_case(name):
		case = Case(program, directory / name)
		if kind == "xbox":
			case.path = case.folder / "d:\\config.toml"
		return case

	case = kind_case("retired")
	text = fresh_file(case, kind)
	number = 0

	def start(values, raw=""):
		nonlocal number
		case = kind_case(f"retired_{number}")
		number += 1
		case.path.write_text(with_lines(text, values) + raw)
		_, output = case.run("get", *values)
		return case, output

	retired = [("display.ray_tracing", "gi", "ao"), ("display.ray_tracing", "GI", "ao"),
		("display.crosshair_position", "centered", "retail")]
	if not shafts_drawn(kind):
		retired.append(("display.glow", "shafts", "on"))
	if kind not in GUIDE_KINDS:
		retired += [("display.menus", "gearbox", "xbox"), ("display.menus", "PC", "xbox")]
	for name, old, new in retired:
		key = name.split(".")[1]
		if f"\n# {key} = " not in text:
			continue
		label = f"retired/{kind}/{name}={old}"
		case, output = start({name: f'"{old}"'})
		check(re.search(rf'^{key} = "{new}"$', case.text(), re.M) and not re.search(rf'^{key} = "{old}"$', case.text(), re.M),
			f"{label}: not written: {value_lines(case.text(), key)}")
		check(f'settings: {name} = "{old}" is retired' in output or name == "display.crosshair_position",
			f"{label}: not in the log: {output}")
		after = case.text()
		values, output = case.get(name)
		check(values[name] == new and case.text() == after and "is retired" not in output, f"{label}: next start {values}")
		check(pending(case)[0] == 0, f"{label}: asked")
	# (still read: the environment, as before)
	if "\n# ray_tracing = " in text:
		case = kind_case("retired_environment")
		case.path.write_text(text)
		values, _ = case.run("get", "display.ray_tracing", environment_extra={"HALO_RAY_TRACING": "gi"})
		check(values["display.ray_tracing"] == "gi" and case.text() == text, f"retired/{kind}: HALO_RAY_TRACING=gi {values}")
	# (the older name of the campaign's loading screen time)
	if "\n# loading_screen_campaign_seconds = " in text:
		case, _ = start({}, "")
		case.path.write_text(text.replace("\n[display]\n", "\n[display]\nloading_screen_min_seconds = 8\n", 1))
		values, _ = case.get("display.loading_screen_campaign_seconds")
		check(float(values["display.loading_screen_campaign_seconds"]) == 8 and "loading_screen_min_seconds" not in case.text(),
			f"retired/{kind}: loading_screen_min_seconds {values}")
	# (the sun's light shafts, where they are drawn: asked once)
	if shafts_drawn(kind) and "\n# glow = " in text:
		# (a file from before the menus' new pages too, at their old default:
		# a file answered before 15 is asked about both in one box)
		text = re.sub(r"^# menus_engine = .*$", '# menus_engine = "widgets"', text, flags=re.M)
		for answered in (None, "13", "14", "15"):
			values = {"display.glow": '"shafts"'}
			if answered:
				values["game.defaults_answered"] = answered
			for answer in ("keep", "new"):
				label = f"retired/{kind}/shafts/{answered}/{answer}"
				case, output = start(values)
				before = case.text()
				count, words = pending(case)
				pages = answered != "15"
				check(count == 1 + pages and "The glow without the sun's light shafts" in words and
					("The new Video, Audio and Network pages" in words) == pages, f"{label}: {words}")
				check(case.get("display.glow")[0]["display.glow"] == "shafts" and case.text() == before, f"{label}: before")
				case.run("answer", answer)
				want = "on" if answer == "new" else "shafts"
				check(re.search(rf'^glow = "{want}"$', case.text(), re.M) and
					re.search(rf"^defaults_answered = {GENERATION}$", case.text(), re.M), f"{label}: {case.text()}")
				check(case.get("display.glow")[0]["display.glow"] == want and pending(case)[0] == 0, f"{label}: after")
		case, _ = start({"display.glow": '"shafts"', "game.defaults_answered": GENERATION})
		check(pending(case)[0] == 0 and case.get("display.glow")[0]["display.glow"] == "shafts", f"retired/{kind}: answered")


def test_touch_controls_default(program, directory, defaults, kind):
	"""input.touch_controls is "auto" (hidden while a controller is used) for
	a new Android file. An older file has it commented out at "on", the
	default it followed, or has no line, and keeps "on": written as a value
	at the first start (no question), the same at the next. A value in a file,
	and the environment, are kept. The other builds have no such setting."""
	key = "input.touch_controls"
	case = Case(program, directory / "touch_new")
	text = fresh_file(case, kind)
	if kind != "android":
		check("touch_controls" not in text, f"touch/{kind}: has the setting")
		return
	values, _ = case.get(key)
	check(values[key] == "auto", f"touch/{kind}: a new file is {values[key]}")
	check(re.search(r'^# touch_controls = "auto"$', text, re.M), f"touch/{kind}: new line: {value_lines(text, 'touch_controls')}")
	check(not value_lines(case.text(), "touch_controls")[0], f"touch/{kind}: a new file writes a value")
	# (an older file: the line commented out at the default of the day)
	case = Case(program, directory / "touch_older")
	text = fresh_file(case, kind)
	older = re.sub(r'^# touch_controls = .*$', '# touch_controls = "on"', text, flags=re.M)
	check(older != text, f"touch/{kind}: no line to make older")
	case.path.write_text(older)
	values, _ = case.get(key)
	check(values[key] == "on", f"touch/{kind}: an older file got {values[key]}")
	check(pending(case)[0] == 0, f"touch/{kind}: an older file is asked: {pending(case)}")
	check(value_lines(case.text(), "touch_controls")[0] == ['touch_controls = "on"'],
		f"touch/{kind}: not written as a value: {value_lines(case.text(), 'touch_controls')}")
	written = case.text()
	values, _ = case.get(key)
	check(values[key] == "on" and case.text() == written, f"touch/{kind}: the next start changed it")
	_, output = case.run("answer", "new")
	values, _ = case.get(key)
	check(values[key] == "on", f"touch/{kind}: the new settings took it: {values[key]}")
	# (values a file names, and the variable)
	for chosen in ("on", "off", "auto"):
		case = Case(program, directory / f"touch_named_{chosen}")
		text = fresh_file(case, kind)
		case.path.write_text(re.sub(r'^# touch_controls = .*$', f'touch_controls = "{chosen}"', text, flags=re.M))
		values, _ = case.get(key)
		check(values[key] == chosen, f"touch/{kind}: named {chosen}: {values[key]}")
	case = Case(program, directory / "touch_environment")
	case.path.write_text(older)
	values, _ = case.run("get", key, environment_extra={"HALO_TOUCH_CONTROLS": "off"})
	check(values[key] == "off", f"touch/{kind}: the variable: {values[key]}")
	# (a file from before the setting had the touch controls on: written once)
	case = Case(program, directory / "touch_before")
	text = fresh_file(case, kind)
	case.path.write_text(re.sub(r'(?:^#[^\n]*\n)*^# touch_controls = .*\n', '', text, flags=re.M))
	check("touch_controls" not in case.text(), f"touch/{kind}: the line is still there")
	values, _ = case.get(key)
	check(values[key] == "on", f"touch/{kind}: a file without the line got {values[key]}")
	check(pending(case)[0] == 0, f"touch/{kind}: a file without the line is asked")


def test_coop_enemies_default(program, directory, defaults, kind):
	"""network.coop_enemies_mode is "none" (the Xbox's: as many enemies as
	alone) for a new file. An older file has it commented out at "per_player",
	the default it followed, and keeps that: written as a value at the first
	start (no question), the same at the next. A value in a file, and the
	environment, are kept; a file without the line follows the new default.
	A file with no line (from before the setting) is written the same way. The
	dedicated server keeps its own defaults and is left out."""
	def case_of(name):
		case = Case(program, directory / f"coop_enemies_{name}")
		if kind == "xbox":
			case.path = case.folder / "d:\\config.toml"
		return case
	key = "network.coop_enemies_mode"
	if kind == "xbox":
		# (the original Xbox has no online co-op: the setting is not in its table)
		return
	case = case_of("new")
	text = fresh_file(case, kind)
	values, _ = case.get(key)
	check(values[key] == "none", f"coop_enemies/{kind}: a new file is {values[key]}")
	check(re.search(r'^# coop_enemies_mode = "none"$', text, re.M), f"coop_enemies/{kind}: new line: {value_lines(text, 'coop_enemies_mode')}")
	check(not value_lines(case.text(), "coop_enemies_mode")[0], f"coop_enemies/{kind}: a new file writes a value")
	if kind == "server":
		return
	# (an older file: the line commented out at the default of the day)
	case = case_of("older")
	text = fresh_file(case, kind)
	older = re.sub(r'^# coop_enemies_mode = .*$', '# coop_enemies_mode = "per_player"', text, flags=re.M)
	check(older != text, f"coop_enemies/{kind}: no line to make older")
	case.path.write_text(older)
	values, output = case.get(key)
	check(values[key] == "per_player", f"coop_enemies/{kind}: an older file got {values[key]}")
	check(pending(case)[0] == 0, f"coop_enemies/{kind}: an older file is asked: {pending(case)}")
	check(value_lines(case.text(), "coop_enemies_mode")[0] == ['coop_enemies_mode = "per_player"'],
		f"coop_enemies/{kind}: not written as a value: {value_lines(case.text(), 'coop_enemies_mode')}")
	written = case.text()
	values, _ = case.get(key)
	check(values[key] == "per_player" and case.text() == written, f"coop_enemies/{kind}: the next start changed it")
	# (the answer to the new-defaults question changes nothing here)
	_, output = case.run("answer", "new")
	values, _ = case.get(key)
	check(values[key] == "per_player", f"coop_enemies/{kind}: the new settings took it: {values[key]}")
	# (values a file names, and the variable)
	for chosen in ("none", "per_player", "multiplier"):
		case = case_of(f"named_{chosen}")
		text = fresh_file(case, kind)
		case.path.write_text(re.sub(r'^# coop_enemies_mode = .*$', f'coop_enemies_mode = "{chosen}"', text, flags=re.M))
		values, _ = case.get(key)
		check(values[key] == chosen, f"coop_enemies/{kind}: named {chosen}: {values[key]}")
		check(value_lines(case.text(), "coop_enemies_mode")[0] == [f'coop_enemies_mode = "{chosen}"'],
			f"coop_enemies/{kind}: {chosen} rewritten: {case.text()!r}")
	case = case_of("environment")
	case.path.write_text(older)
	values, _ = case.run("get", key, environment_extra={"HALO_NET_COOP_ENEMIES_MODE": "multiplier"})
	check(values[key] == "multiplier", f"coop_enemies/{kind}: the variable: {values[key]}")
	# (a file from before the setting hosted at "per_player": written once)
	case = case_of("before")
	text = fresh_file(case, kind)
	case.path.write_text(re.sub(r'(?:^#[^\n]*\n)*^# coop_enemies_mode = .*\n', '', text, flags=re.M))
	check("coop_enemies_mode" not in case.text(), f"coop_enemies/{kind}: the line is still there")
	values, _ = case.get(key)
	check(values[key] == "per_player", f"coop_enemies/{kind}: a file without the line got {values[key]}")
	check(pending(case)[0] == 0, f"coop_enemies/{kind}: a file without the line is asked")
	check([line.strip() for line in value_lines(case.text(), "coop_enemies_mode")[0]] == ['coop_enemies_mode = "per_player"'],
		f"coop_enemies/{kind}: not written once: {value_lines(case.text(), 'coop_enemies_mode')}")
	written = case.text()
	values, _ = case.get(key)
	check(values[key] == "per_player" and case.text() == written, f"coop_enemies/{kind}: the next start changed it")
	# (a version 2 file with a value beside the comment keeps the value)
	for chosen in ("none", "multiplier"):
		case = case_of(f"beside_{chosen}")
		text = fresh_file(case, kind)
		case.path.write_text(re.sub(r'^# coop_enemies_mode = .*$',
			f'# coop_enemies_mode = "per_player"\ncoop_enemies_mode = "{chosen}"', text, flags=re.M))
		values, _ = case.get(key)
		check(values[key] == chosen, f"coop_enemies/{kind}: beside the comment, {chosen}: {values[key]}")
		check(value_lines(case.text(), "coop_enemies_mode")[0] == [f'coop_enemies_mode = "{chosen}"'],
			f"coop_enemies/{kind}: beside the comment, {chosen} rewritten: {case.text()!r}")
	# (no file at all: a new install is none, as the first check)


def test_menus_engine_xbox_set(program, directory, defaults, kind):
	"""The overlay's settings pages are the Chupathingy menus' only: a file
	from the previous release that names the Xbox menus (or the retired
	Gearbox ones) is not asked about them, and keeps following the default;
	one that names the Chupathingy menus, or leaves them at the Xbox's old
	default (asked to move to the Chupathingy menus), is asked."""
	if "display.menus_engine" not in CHANGED.get(kind, []):
		return
	words = "The new Video, Audio and Network pages"
	for menus, asked in (("xbox", False), ("gearbox", False), ("chupathingy", True), (None, True)):
		case = Case(program, directory / f"menus_engine_{menus or 'default'}")
		text = previous_release_file(case, kind)
		if menus:
			text = re.sub(r"^# menus = .*$", f'menus = "{menus}"', text, flags=re.M)
		case.path.write_text(text)
		count, output = pending(case)
		check((words in output) == asked, f"menus_engine/{kind}: menus {menus}: asked {words in output}: {output}")
		for answer in ("new", "keep"):
			case.path.write_text(text)
			case.run("answer", answer)
			after = case.text()
			values, _ = case.get("display.menus_engine")
			if asked and answer == "keep":
				check(values["display.menus_engine"] == "widgets", f"menus_engine/{kind}: menus {menus}: keep: {values}")
			else:
				check(values["display.menus_engine"] == "overlay", f"menus_engine/{kind}: menus {menus}/{answer}: {values}")
				check(not re.search(r'^menus_engine = ', after, re.M), f"menus_engine/{kind}: menus {menus}/{answer}: written")
			if count:
				check(re.search(rf"^defaults_answered = {GENERATION}$", after, re.M), f"menus_engine/{kind}: {menus}/{answer}: not answered")


def test_packaged_install(program, directory, defaults, kind):
	"""A packaged install (packaged_install.h: HALO_PACKAGED, or a file named
	"packaged" beside the executable): update.auto is off and stays off; on
	Linux its config.toml is in the save root's usual place, as is a game's in
	a folder it cannot write with no setup of its own. Elsewhere, and in a
	normal install, nothing changes."""
	if kind == "console":
		# (a console has no updater)
		return
	home = directory / "packaged-home"
	own = home / "chupathingyce" / "config.toml"
	linux = sys.platform.startswith("linux") and kind != "android"
	extra = {"XDG_DATA_HOME": str(home), "HOME": str(home)}
	# (a normal install: as before, beside the executable)
	case = Case(program, directory / "not-packaged")
	values, _ = case.run("get", "update.auto", environment_extra=extra)
	check(values["update.auto"] == "true", f"normal install: update.auto {values}")
	check(case.path.exists() and not own.exists(), "normal install: config.toml not beside the executable")
	for mark in ("environment", "file"):
		if own.exists():
			own.unlink()
		case = Case(program, directory / f"packaged-{mark}")
		environment = dict(extra)
		if mark == "environment":
			environment["HALO_PACKAGED"] = "1"
		else:
			(case.folder / "packaged").write_text('manager = "pacman"\n')
		values, _ = case.run("get", "update.auto", environment_extra=environment)
		if kind == "android":
			check(values["update.auto"] == "true", f"android: packaged changed update.auto {values}")
			continue
		check(values["update.auto"] == "false", f"packaged ({mark}): update.auto {values}")
		values, output = case.run("write", "update.auto", "true", environment_extra=environment)
		check("write failed" in output and values["update.auto"] == "false",
			f"packaged ({mark}): update.auto was turned on: {output}")
		if linux:
			check(own.exists() and not case.path.exists(), f"packaged ({mark}): config.toml not in {own.parent}")
		else:
			check(case.path.exists(), f"packaged ({mark}): config.toml moved off Linux")
	if not linux or os.geteuid() == 0:
		return
	# (a folder the game cannot write: its config.toml in the save root's
	# place, unless the folder has one of its own, which is kept)
	for has_setup in (False, True):
		if own.exists():
			own.unlink()
		case = Case(program, directory / f"read-only-{has_setup}")
		if has_setup:
			case.path.write_text("config_version = 2\n\n[display]\nvsync = false\n")
		case.folder.chmod(0o555)
		try:
			values, _ = case.run("get", "display.vsync", "update.auto", environment_extra=extra)
		finally:
			case.folder.chmod(0o755)
		check(values["update.auto"] == "true", f"read-only folder: update.auto {values}")
		if has_setup:
			check(values["display.vsync"] == "false" and not own.exists(),
				f"read-only folder with config.toml: not kept {values}")
		else:
			check(own.exists() and not case.path.exists(), "read-only folder: config.toml not in the save root's place")


def test_server_file(program, directory, defaults, kind):
	"""The dedicated server's file: only the settings it reads, in the
	game's layout (its own top block, each section's note, commented-out
	defaults). The game's settings it leaves out still work: an older file's
	lines and their environment variables set them, the file's lines stay as
	they are, and nothing is said about them in the log."""
	if kind != "server":
		return
	case = Case(program, directory / "server_new")
	values, output = case.get(*SERVER_WRITTEN, *SERVER_LEFT_OUT)
	text = case.text()
	headers = re.findall(r"^\[([a-z_]+)\]$", text, re.M)
	check(headers == SERVER_SECTIONS, f"server: sections {headers}")
	check("admin/settings.toml" in text, "server: the top block does not name the server's own settings file")
	for name in SERVER_WRITTEN:
		lines, commented = value_lines(text, name.split(".")[1])
		check(not lines and len(commented) == 1, f"server: {name} is not commented out once: {lines} {commented}")
	for name in SERVER_LEFT_OUT:
		lines, commented = value_lines(text, name.split(".")[1])
		check(not lines and not commented, f"server: {name} is in the file: {lines} {commented}")
	check(values["display.interpolation"] == "true" and float(values["audio.volume"]) == 1.0,
		f"server: a left-out setting lost its default: {values}")
	check("Server Setup in the menus" not in text, "server: the game's note for [network]")
	# (the server's own help where the game's speaks to a player)
	for words in ("the debug telnet console (debug.telnet_console)", "HALO_DEDICATED_PUBLIC decides",
			"false keeps the\n# server to the local network", "holds maps/ and playlists/"):
		check(words in text, f"server: the server's help is missing: {words}")
	for words in ("Lets your console and cheats", "Online Games (the Server Browser", "keeps\n# you to the local",
			"holds the maps folder"):
		check(words not in text, f"server: the game's help for a player: {words}")
	before = case.text()
	case.get("display.vsync")
	check(case.text() == before and pending(case)[0] == 0, "server: changed or asked on the next start")
	# (the environment still sets a setting the file leaves out)
	values, _ = case.run("get", "display.interpolation", "audio.volume",
		environment_extra={"HALO_INTERPOLATION": "false", "HALO_VOLUME": "0.25"})
	check(values["display.interpolation"] == "false" and float(values["audio.volume"]) == 0.25,
		f"server: the environment is ignored for a left-out setting: {values}")
	# a short file with only the game's sections: they are read and kept; the
	# server's own settings are added, the game's are not
	case = Case(program, directory / "server_short")
	short = "config_version = 2\n\n[display]\ninterpolation = false\n\n[audio]\nvolume = 0.5\n"
	case.path.write_text(short)
	values, output = case.get("display.interpolation", "audio.volume", "network.tunnel_port")
	check(values["display.interpolation"] == "false" and float(values["audio.volume"]) == 0.5,
		f"server/short: the file's values are not read: {values}")
	check("unknown setting" not in output, f"server/short: {output}")
	text = case.text()
	check(text.startswith(short), f"server/short: the file's own lines changed: {text[:200]}")
	check(re.search(r"^# tunnel_port = 0$", text, re.M), "server/short: the server's settings were not added")
	check(not re.search(r"^# vsync = ", text, re.M) and not re.search(r"^# move_forward = ", text, re.M),
		"server/short: the game's settings were added")
	# the whole file an earlier server wrote: left as it is, its values read
	case = Case(program, directory / "server_old")
	old = OLD_SERVER_FILE.replace("# volume = 1.0", "volume = 0.5", 1)
	old = re.sub(r"^# vsync = .*$", "vsync = false", old, count=1, flags=re.M)
	case.path.write_text(old)
	values, output = case.get("display.vsync", "audio.volume", "network.tunnel_port")
	check(values["display.vsync"] == "false" and float(values["audio.volume"]) == 0.5 and
		values["network.tunnel_port"] == "0", f"server/old: {values}")
	check("unknown setting" not in output and "cannot be read" not in output, f"server/old: {output}")
	check(case.text() == old, "server/old: an earlier server's file was changed")
	check(pending(case)[0] == 0, "server/old: asked about something")


def test_follow_file(program, directory, defaults, kind):
	"""config.toml edited while the game runs: a live setting (the volumes)
	is seen within about a second even though config_changes is called
	for every glyph drawn, and that call stays cheap."""
	case = Case(program, directory / "follow")
	case.path.write_text("[audio]\n# effects_volume = 1.0\n")
	values, output = case.run("follow", str(case.path))
	match = re.search(r"follow_ms=(\d+) moved=(\d)", output)
	if kind == "console":
		return
	check(match is not None, f"follow/{kind}: no answer: {output!r}")
	check(match.group(2) == "1", f"follow/{kind}: an edit of config.toml was not seen")
	check(int(match.group(1)) <= 2500, f"follow/{kind}: an edit took {match.group(1)} ms to be seen")
	_, output = case.run("bench", "2000000")
	match = re.search(r"bench_ns_per_call=([0-9.]+)", output)
	check(match is not None, f"follow/{kind}: no timing: {output!r}")
	# (generous: a call is a few nanoseconds; a clock call or a file look
	# on every call would be many times this)
	check(float(match.group(1)) < 200.0, f"follow/{kind}: config_changes takes {match.group(1)} ns a call")


def test_renderer_round_trip(program, directory, defaults, kind):
	"""The renderer the setup screen chooses (display.renderer, written as
	its RENDERER row writes it) is what the next start reads (#1665: the
	setup screen starts the game again for it, a new process), and choosing
	OpenGL again goes back the same way."""
	# (the bgfx builds': DEFINES' desktop has HALO_BGFX, as the Windows,
	# Mac and Linux 64-bit builds do)
	if kind != "desktop":
		return
	case = Case(program, directory / "renderer")
	fresh_file(case, kind)
	values, _ = case.get("display.renderer")
	check(values["display.renderer"] == "bgfx", f"renderer/{kind}: the default is {values['display.renderer']}")
	for chosen in ("bgfx", "d3d11", "d3d12", "gl"):
		case.run("write", "display.renderer", chosen)
		values, _ = case.get("display.renderer")
		check(values["display.renderer"] == chosen, f"renderer/{kind}: wrote {chosen}, read {values['display.renderer']}")
		lines, _ = value_lines(case.text(), "renderer")
		check(lines == [f'renderer = "{chosen}"'], f"renderer/{kind}: {chosen}: the file has {lines}")
		# (and the question about new defaults leaves the player's choice)
		case.run("answer", "new")
		values, _ = case.get("display.renderer")
		check(values["display.renderer"] == chosen, f"renderer/{kind}: {chosen} became {values['display.renderer']}")


def test_windows_nvidia_renderer(program, directory):
	"""Windows on an NVIDIA card (#4712): while display.renderer follows the
	default, Direct3D 12, the RENDERER row shows Direct3D 11, the one that
	draws (config_renderer_shown); another card's shows Direct3D 12. Picking
	Direct3D 12 there writes it, uncommented and chosen, though it is the
	default, and it then draws and shows. A file that names it, or
	display.vulkan_blocklist = false, keeps Direct3D 12 too."""
	case = Case(program, directory / "nvidia_follows")
	text = fresh_file(case, "windows64")
	for card, expected in (("nvidia", "d3d11"), ("other", "d3d12")):
		values, _ = case.run("renderer", card)
		check(values["display.renderer_shown"] == expected, f"nvidia/{card}: shows {values['display.renderer_shown']}")
		check(values["display.renderer_chosen"] == "0", f"nvidia/{card}: chosen before a pick")
	check(case.text() == text, "nvidia: the file changed without a pick")
	values, _ = case.run("renderer", "nvidia", "d3d12")
	check(values["display.renderer_shown"] == "d3d12", f"nvidia/picked: shows {values['display.renderer_shown']}")
	check(values["display.renderer_chosen"] == "1", "nvidia/picked: not chosen")
	lines, commented = value_lines(case.text(), "renderer")
	check(lines == ['renderer = "d3d12"'] and not commented, f"nvidia/picked: {lines} {commented}")
	values, _ = case.run("renderer", "nvidia")
	check(values["display.renderer_shown"] == "d3d12", f"nvidia/picked/next run: shows {values['display.renderer_shown']}")
	check(values["display.renderer_chosen"] == "1", "nvidia/picked/next run: not chosen")
	# (another pick on the row, then back: what the menu leaves)
	values, _ = case.run("renderer", "nvidia", "d3d11")
	check(values["display.renderer_shown"] == "d3d11", f"nvidia/d3d11: shows {values['display.renderer_shown']}")
	case = Case(program, directory / "nvidia_blocklist_off")
	text = fresh_file(case, "windows64")
	case.path.write_text(re.sub(r"^# vulkan_blocklist = .*$", "vulkan_blocklist = false", text, flags=re.M))
	values, _ = case.run("renderer", "nvidia")
	check(values["display.renderer_shown"] == "d3d12", f"nvidia/blocklist off: shows {values['display.renderer_shown']}")


def test_windows_renderer_default(program, directory):
	"""Windows' renderer default, Direct3D 12 since 0.9.3 (port_config.h's
	HALO_BGFX_D3D12_DEFAULT; the "windows64" build of DEFINES): a new file
	has it; a 0.9.2 file (answered at 8) that followed OpenGL is asked once, in the words
	"Direct3D 12 renderer"; a file that followed bgfx's old default (Vulkan,
	commented out, the question answered) follows Direct3D 12 unasked; and a
	renderer the player chose, Vulkan ("bgfx") among them, is kept."""
	case = Case(program, directory / "new")
	text = fresh_file(case, "windows64")
	values, _ = case.get("display.renderer")
	check(values["display.renderer"] == "d3d12", f"windows/new: the default is {values['display.renderer']}")
	lines, commented = value_lines(text, "renderer")
	check(not lines and commented == ['# renderer = "d3d12"'], f"windows/new: {lines} {commented}")
	for answer, expected in (("keep", "gl"), ("new", "d3d12")):
		case = Case(program, directory / f"previous_{answer}")
		text = fresh_file(case, "windows64")
		text = text.replace('# renderer = "d3d12"', '# renderer = "gl"')
		text = re.sub(r"^# defaults_answered = .*$", "defaults_answered = 8", text, flags=re.M)
		case.path.write_text(text)
		values, _ = case.get("display.renderer")
		check(values["display.renderer"] == "gl", f"windows/previous/{answer}: {values['display.renderer']} before the answer")
		count, output = pending(case)
		check("Direct3D 12 renderer" in output, f"windows/previous/{answer}: not asked about Direct3D 12: {output}")
		case.run("answer", answer)
		values, _ = case.get("display.renderer")
		check(values["display.renderer"] == expected, f"windows/previous/{answer}: {values['display.renderer']}, not {expected}")
	# (a file a bgfx build wrote while Vulkan was the default, answered)
	case = Case(program, directory / "followed_bgfx")
	text = fresh_file(case, "windows64")
	case.path.write_text(text.replace('# renderer = "d3d12"', '# renderer = "bgfx"'))
	values, _ = case.get("display.renderer")
	check(values["display.renderer"] == "d3d12", f"windows/followed: {values['display.renderer']}")
	count, output = pending(case)
	check(count == 0, f"windows/followed: asked: {output}")
	for chosen in ("bgfx", "d3d11", "d3d12", "gl", "bgfx-gl"):
		case = Case(program, directory / f"chosen_{chosen}")
		text = fresh_file(case, "windows64")
		case.path.write_text(text.replace('# renderer = "d3d12"', f'renderer = "{chosen}"'))
		case.run("answer", "new")
		values, _ = case.get("display.renderer")
		check(values["display.renderer"] == chosen, f"windows/chosen: {chosen} became {values['display.renderer']}")


# the [tuning] lines (port_config.c's config_tuning_apply): short, stable,
# one knob after another as "name=value" with where it came from after a
# value that is not the default
TUNING_SOURCE = r"(?:\((?:preset|hand|clamped|invalid)\))?"
TUNING_KNOB = rf"[a-z_]+=[^ ()]+{TUNING_SOURCE}"
TUNING_SUMMARY = rf"preset=(?:xbox|chupathingy|performance)(?: {TUNING_KNOB})*"


def tuning_lines(output):
	"""The log's tuning: lines, without the test's "log: "."""
	return [line[len("log: "):] for line in output.splitlines() if line.startswith("log: tuning:")]


def tuning_knobs(line):
	"""A summary's knobs: {short name: (value, source)}."""
	line = line[line.index("preset="):]
	return {name: (value, source) for name, value, source in
		re.findall(r"(?:^| )([a-z_]+)=([^ ()]+)(\([a-z]+\))?", line)}


def set_tuning_file(case, kind, values):
	"""A new file with values written in place of their commented lines:
	{"section.key": "value as TOML"}."""
	text = fresh_file(case, kind)
	for name, value in values.items():
		key = name.split(".", 1)[1]
		text, count = re.subn(rf"^# {key} = .*$", f"{key} = {value}", text, count=1, flags=re.M)
		check(count == 1, f"tuning: no {name} line to set")
	case.path.write_text(text)


def test_tuning(program, directory, defaults, kind):
	"""[tuning]: its section in a new file; the default preset changes
	nothing; Performance fills in only the knobs the player left unset, never
	raises a build's own limit; a value out of range
	is held in it and a word that is none of a knob's is its default, each
	said in the log; the boot, map and change lines keep their form; and the
	dedicated server has no knobs and says nothing."""
	case = Case(program, directory / "tuning")
	values, output = case.get("display.preset", "tuning.present_mode", "display.particle_limit")
	lines = tuning_lines(output)
	if kind == "server":
		check(not lines, f"tuning/server: lines {lines}")
		check("[tuning]" not in case.text(), "tuning/server: a [tuning] section")
		return
	text = case.text()
	if sys.platform == "darwin" and kind == "desktop":
		# (the Mac's build has no tuning.present_mode in its file or its
		# knobs: neither of its renderers can, #1667; the other builds below
		# check the rest)
		check("\n[tuning]\n" in text and '# preset = "chupathingy"' in text and "present_mode" not in text,
			"tuning/mac: the file's [tuning]")
		check("present=" not in lines[0], f"tuning/mac: {lines[0]!r}")
		return
	check("\n[tuning]\n" in text and '# preset = "chupathingy"' in text and '# present_mode = "vblank"' in text,
		"tuning: not in a new file")
	check("texture_cache" not in text, "tuning: the original Xbox's texture_cache in another build's file")
	check(values["display.preset"] == "chupathingy" and values["tuning.present_mode"] == "vblank", f"tuning: {values}")
	check(values["display.particle_limit"] == defaults.get("display.particle_limit", "4096"), f"tuning: {values}")
	check(len(lines) == 2, f"tuning: boot lines {lines}")
	check(re.fullmatch(rf"tuning: at=boot {TUNING_SUMMARY}", lines[0]), f"tuning: boot line {lines[0]!r}")
	check(lines[1] == "tuning: differs from the defaults: none", f"tuning: {lines[1]!r}")
	check("(" not in lines[0], f"tuning: the default preset marks a knob: {lines[0]}")
	retail = tuning_knobs(lines[0])
	check({"lights", "specular", "particles", "present"} <= set(retail), f"tuning: knobs {sorted(retail)}")
	# (the summary function and the map line say the same)
	_, output = case.run("tuning")
	summary = re.search(r"^tuning_summary=(.*)$", output, re.M).group(1)
	check(f"log: tuning: at=map {summary}" in output, f"tuning: map line {output}")
	check(summary == lines[0][len("tuning: at=boot "):], f"tuning: summary {summary!r}")
	check(len(summary) < 300, f"tuning: summary {len(summary)} long")
	check(not re.search(r"\d+\.\d+\.\d+\.\d+|/Users/|/home/|\\\\", summary), f"tuning: summary {summary}")
	potato = dict(re.findall(r"^performance\.([a-z_.]+)=(.*)$", output, re.M))
	check(potato.get("display.particle_limit") == "1024" and potato.get("display.dynamic_light_limit") == "8",
		f"tuning: Performance's knobs {potato}")

	# performance, with the particles set by hand
	case = Case(program, directory / "tuning_potato")
	set_tuning_file(case, kind, {"display.preset": '"performance"', "display.particle_limit": "512"})
	values, output = case.get("display.particle_limit", "display.dynamic_light_limit", "display.specular_light_limit",
		"display.particle_ticks", "display.shadow_resolution")
	check(values["display.particle_limit"] == "512", f"tuning/potato: the player's 512 lost: {values}")
	check(values["display.dynamic_light_limit"] == "8" and values["display.specular_light_limit"] == "2",
		f"tuning/potato: {values}")
	check(values["display.particle_ticks"] == "true" and values["display.shadow_resolution"] == "128",
		f"tuning/potato: {values}")
	lines = tuning_lines(output)
	knobs = tuning_knobs(lines[0])
	check(re.fullmatch(rf"tuning: at=boot {TUNING_SUMMARY}", lines[0]), f"tuning/potato: {lines[0]!r}")
	check(knobs["preset"] == ("performance", "") and knobs["particles"] == ("512", "(hand)"), f"tuning/potato: {knobs}")
	check(knobs["shadows"] == ("128", "(preset)"), f"tuning/potato: {knobs}")
	check(lines[1].startswith("tuning: differs from the defaults: preset=performance ") and "particles=512(hand)" in lines[1]
		and ("aniso=" in lines[1]) == (DEFAULTS[kind].get("display.anisotropic_filtering", "0") != "0"),
		f"tuning/potato: {lines[1]!r}")
	# (potato sets knobs here: nothing to own up to)
	check(not any("changes nothing" in line for line in lines), f"tuning/potato: {lines}")
	# (each potato knob this build has is at the preset's value but the one set by hand)
	for name, value in potato.items():
		if name != "display.particle_limit":
			got, _ = case.get(name)
			check(got[name] == value, f"tuning/potato: {name} is {got[name]}, not {value}")
	# (one set by hand: the PRESET row shows CUSTOM)
	_, output = case.run("preset")
	check("preset_shown=custom" in output, f"tuning/potato: shown {output}")
	# the preset changed by the menus: change lines; the knob set by hand stays
	_, output = case.run("write", "display.preset", "chupathingy")
	changes = [line for line in tuning_lines(output) if line.startswith("tuning: change")]
	check("tuning: change preset=performance->chupathingy" in changes, f"tuning/change: {changes}")
	check(all(re.fullmatch(rf"tuning: change (?:preset=[a-z-]+->[a-z-]+|{TUNING_KNOB.replace('=[^ ()]+', '=[^ ()]+->[^ ()]+')})",
		line) for line in changes), f"tuning/change: {changes}")
	check(not any(line.startswith("tuning: change particles=") for line in changes), f"tuning/change: {changes}")
	values, _ = case.get("display.dynamic_light_limit", "display.particle_limit", "display.shadow_resolution",
		"tuning.present_mode")
	check(values["display.particle_limit"] == "512" and values["display.shadow_resolution"] == defaults["display.shadow_resolution"],
		f"tuning/chupathingy: {values}")
	check(values["display.dynamic_light_limit"] == defaults.get("display.dynamic_light_limit", "0") and
		values["tuning.present_mode"] == "vblank", f"tuning/chupathingy: {values}")
	# Performance again, then the player's knob back to its default: it follows the preset again
	case.run("write", "display.preset", "performance")
	_, output = case.run("reset", "display.particle_limit")
	check("tuning: change particles=512->1024(preset)" in tuning_lines(output), f"tuning/reset: {tuning_lines(output)}")
	# Performance chosen as the PRESET row does: the player's knobs follow it again, and it shows
	case.run("write", "display.particle_limit", "512")
	_, output = case.run("preset", "performance")
	values, _ = case.get("display.particle_limit")
	check("preset_shown=performance" in output and values["display.particle_limit"] == "1024",
		f"tuning/choose: {values} {output}")
	check("\nparticle_limit" not in case.text(), "tuning/choose: the player's knob kept in the file")

	# out of range and not a word: held, or the default, said once each
	case = Case(program, directory / "tuning_bad")
	set_tuning_file(case, kind, {"display.preset": '"turbo"', "tuning.present_mode": '"sometimes"',
		"display.dynamic_light_limit": "-5", "display.particle_limit": "999999"})
	values, output = case.get("display.preset", "tuning.present_mode", "display.dynamic_light_limit",
		"display.particle_limit")
	lines = tuning_lines(output) + [line[len("log: "):] for line in output.splitlines() if line.startswith("log: preset:")]
	check(values["display.preset"] == "chupathingy" and values["tuning.present_mode"] == "vblank", f"tuning/bad: {values}")
	check(values["display.dynamic_light_limit"] == "0", f"tuning/bad: {values}")
	most = int(values["display.particle_limit"])
	check(0 < most < 999999, f"tuning/bad: {values}")
	check(sum("display.preset" in line and "turbo" in line for line in lines) == 1, f"tuning/bad: {lines}")
	check(sum("present_mode" in line and "sometimes" in line for line in lines) == 1, f"tuning/bad: {lines}")
	check(sum("display.particle_limit = 999999 is out of" in line for line in lines) == 1, f"tuning/bad: {lines}")
	knobs = tuning_knobs(next(line for line in lines if line.startswith("tuning: at=boot")))
	check(knobs["lights"] == ("0", "(clamped)") and knobs["particles"] == (str(most), "(clamped)") and
		knobs["present"] == ("vblank", "(invalid)"), f"tuning/bad: {knobs}")
	# (the file is left as the player wrote it)
	check('preset = "turbo"' in case.text(), "tuning/bad: the file was changed")

	# the environment is the player's too (tuning.preset's variable, until
	# v0.9.3, still read: "potato" is Performance)
	case = Case(program, directory / "tuning_environment")
	values, output = case.run("get", "display.dynamic_light_limit", "display.particle_limit",
		environment_extra={"HALO_TUNING_PRESET": "potato", "HALO_PARTICLE_LIMIT": "3000"})
	check(values["display.dynamic_light_limit"] == "8" and values["display.particle_limit"] == "3000",
		f"tuning/environment: {values}")


def test_tuning_drawing_knobs(program, directory, defaults, kind):
	"""[tuning]'s drawing knobs (render.c's render_tuning): each in a new
	file at the retail value (every particle, every pass, the Xbox's 30
	pixel shadows, no object left out), unmarked in the boot line; a number
	out of range held in it and a word that is none of tuning.effects' its
	default, each said in the log; and the environment's value the player's."""
	if kind == "server":
		return
	case = Case(program, directory / "tuning_drawing")
	values, output = case.get(*DRAWING_KNOBS)
	text = case.text()
	for line in ("# particle_thinning = 1", '# effects = "full"', "# shadow_pixels = 30", "# object_cull_pixels = 0"):
		check(line in text, f"tuning/drawing: no {line!r} in a new file")
	check(values == {"tuning.particle_thinning": "1", "tuning.effects": "full", "tuning.shadow_pixels": "30",
		"tuning.object_cull_pixels": "0"}, f"tuning/drawing: {values}")
	boot = next(line for line in tuning_lines(output) if line.startswith("tuning: at=boot"))
	knobs = tuning_knobs(boot)
	check(knobs["thinning"] == ("1", "") and knobs["effects"] == ("full", "") and knobs["shadow_pixels"] == ("30", "")
		and knobs["cull_pixels"] == ("0", ""), f"tuning/drawing: {knobs}")
	# (the most they go, by hand: kept, marked as the player's)
	case = Case(program, directory / "tuning_drawing_most")
	set_tuning_file(case, kind, {"tuning.particle_thinning": "4", "tuning.effects": '"minimal"',
		"tuning.shadow_pixels": "400", "tuning.object_cull_pixels": "16"})
	values, output = case.get(*DRAWING_KNOBS)
	check(values == {"tuning.particle_thinning": "4", "tuning.effects": "minimal", "tuning.shadow_pixels": "400",
		"tuning.object_cull_pixels": "16"}, f"tuning/drawing/most: {values}")
	differs = next(line for line in tuning_lines(output) if line.startswith("tuning: differs"))
	for knob in ("thinning=4(hand)", "effects=minimal(hand)", "shadow_pixels=400(hand)", "cull_pixels=16(hand)"):
		check(knob in differs, f"tuning/drawing/most: no {knob} in {differs!r}")
	# out of range and not a word
	case = Case(program, directory / "tuning_drawing_bad")
	set_tuning_file(case, kind, {"tuning.particle_thinning": "9", "tuning.effects": '"ultra"',
		"tuning.shadow_pixels": "5", "tuning.object_cull_pixels": "-3"})
	values, output = case.get(*DRAWING_KNOBS)
	check(values == {"tuning.particle_thinning": "4", "tuning.effects": "full", "tuning.shadow_pixels": "30",
		"tuning.object_cull_pixels": "0"}, f"tuning/drawing/bad: {values}")
	lines = tuning_lines(output)
	for said in ("tuning.particle_thinning = 9 is out of 1 to 4; using 4", "tuning.shadow_pixels = 5 is out of 30 to 400; using 30",
			"tuning.object_cull_pixels = -3 is out of 0 to 16; using 0", 'tuning.effects = "ultra" is not one of its words; using "full"'):
		check(sum(said in line for line in lines) == 1, f"tuning/drawing/bad: {said!r} not said once: {lines}")
	knobs = tuning_knobs(next(line for line in lines if line.startswith("tuning: at=boot")))
	check(knobs["thinning"] == ("4", "(clamped)") and knobs["effects"] == ("full", "(invalid)") and
		knobs["shadow_pixels"] == ("30", "(clamped)") and knobs["cull_pixels"] == ("0", "(clamped)"),
		f"tuning/drawing/bad: {knobs}")
	# the environment
	case = Case(program, directory / "tuning_drawing_environment")
	values, _ = case.run("get", *DRAWING_KNOBS, environment_extra={"HALO_PARTICLE_THINNING": "2",
		"HALO_TUNING_EFFECTS": "reduced", "HALO_SHADOW_PIXELS": "90", "HALO_OBJECT_CULL_PIXELS": "4"})
	check(values == {"tuning.particle_thinning": "2", "tuning.effects": "reduced", "tuning.shadow_pixels": "90",
		"tuning.object_cull_pixels": "4"}, f"tuning/drawing/environment: {values}")


def look_lines(output):
	"""The log's look: lines, without the test's "log: "."""
	return [line[len("log: "):] for line in output.splitlines() if line.startswith("log: look:")]


def look_knobs(line):
	"""A look line's knobs: {short name: (value, source)}."""
	line = line[line.index("look="):]
	return {name: (value, source) for name, value, source in
		re.findall(r"(?:^| )([a-z_]+)=([^ ()]+)(\([a-z]+\))?", line)}


def set_look_file(case, kind, values):
	"""A new file with values written in place of their commented lines."""
	text = fresh_file(case, kind)
	for name, value in values.items():
		key = name.split(".", 1)[1]
		text, count = re.subn(rf"^# {key} = .*$", f"{key} = {value}", text, count=1, flags=re.M)
		check(count == 1, f"look: no {name} line to set")
	case.path.write_text(text)


LOOK_SETTINGS = ("display.preset", "display.shadow_resolution", "display.doors_block_light",
	"display.scoreboard_background", "display.high_res_hud", "display.high_res_text", "display.hud_safe_zone")


def setting_lines(case, *words):
	"""The console's setting command on words: its lines, (kind, text)."""
	_, output = case.run("setting", *words)
	return [(int(kind), text) for kind, text in re.findall(r"^say(\d): (.*)$", output, re.M)], output


def test_setting_command(program, directory, defaults, kind):
	"""The console's setting command: a setting shown with its default; set
	as config.toml would set it (a boolean's words, a number, a word of its
	list in any case, quotes taken off) and written there, with a log line;
	a value it can't take, or a key that is none, refused in one line and
	the file left; the start of a key lists the settings; a token hidden;
	and in a network game a held knob says so."""
	case = Case(program, directory / "setting")
	lines, _ = setting_lines(case, "display.vsync")
	check(lines == [(0, "display.vsync = true"), (1, "Default: true.")], f"setting: shown {lines}")
	lines, output = setting_lines(case, "display.vsync", "off")
	check(lines == [(0, "display.vsync = false")], f"setting: set {lines}")
	check("log: settings: the console set display.vsync = false" in output, f"setting: no log line {output}")
	values, commented = value_lines(case.text(), "vsync")
	check(values == ["vsync = false"], f"setting: the file has {values}")
	before = case.text()
	for words, refusal in (
		(("display.vsync", "maybe"), "setting: display.vsync is true or false"),
		(("display.theme", "purple"), 'setting: display.theme takes "blue", "red", "green", "orange" or "live"'),
		(("display.max_fps", "2x"), "setting: display.max_fps takes a whole number"),
		(("display.field_of_view", "wide"), "setting: display.field_of_view takes a number"),
		(("nothing.at_all", "1"), "setting: no setting is named nothing.at_all"),
		(("nothing.at_all",), "setting: no setting is named nothing.at_all"),
	):
		if kind == "server" and words[0] != "nothing.at_all":
			continue
		lines, _ = setting_lines(case, *words)
		check(lines == [(2, refusal)], f"setting {words}: {lines}")
	check(case.text() == before, "setting: a refused value changed the file")
	if kind != "server":
		lines, _ = setting_lines(case, "display.theme", '"RED"')
		check(lines == [(0, 'display.theme = "red"')], f"setting: a word {lines}")
		lines, _ = setting_lines(case, "display.field_of_view", "90")
		check(lines == [(0, "display.field_of_view = 90")], f"setting: a number {lines}")
		# (a [tuning] knob out of its range, held in it as config.toml's would be)
		lines, output = setting_lines(case, "display.particle_limit", "99999999")
		check(len(lines) == 1 and lines[0][1] != "display.particle_limit = 99999999", f"setting: not held {lines}")
		check("(clamped)" in output, f"setting: no tuning line {output}")
		lines, _ = setting_lines(case, "--network", "display.particle_limit", "512")
		check(lines == [(0, "display.particle_limit = 512"), (1, "A network game keeps at least 1024 particles.")],
			f"setting: network {lines}")
	lines, _ = setting_lines(case, "network.events_token", "abc123")
	check(lines == [(0, "network.events_token = (hidden)")], f"setting: token {lines}")
	lines, _ = setting_lines(case, "network.events_token")
	check(lines == [(0, "network.events_token = (hidden)")], f"setting: token shown {lines}")
	lines, _ = setting_lines(case, "network.")
	check(len(lines) > 5 and all(text.startswith("network.") for _, text in lines[:-1]), f"setting: list {lines}")
	check(lines[-1] == (1, f"{len(lines) - 1} settings. setting <key> <value> sets one."), f"setting: {lines[-1]}")
	everything, _ = setting_lines(case)
	check(len(everything) > len(lines), f"setting: all {len(everything)}")


def test_look(program, directory, defaults, kind):
	"""display.preset's look: "chupathingy" by default, every setting at its
	own default and nothing marked; "xbox" gives the settings it names the
	original game's values, but one the player set keeps theirs; a change in
	the menus is said in change lines, and a reset follows the default
	preset again; Performance's value comes first and the look's is the
	default under it; another word is the default preset, said once; the
	environment is the player's; and the dedicated server has no preset."""
	case = Case(program, directory / "look")
	values, output = case.get(*LOOK_SETTINGS)
	lines = look_lines(output)
	if kind == "server":
		check(not lines, f"look/server: lines {lines}")
		check("\n# preset = " not in case.text(), "look/server: display.preset in its file")
		return
	check('\n# preset = "chupathingy"\n' in case.text(), "look: not in a new file")
	check("\n# look = " not in case.text(), "look: the retired display.look in a new file")
	check(values["display.preset"] == "chupathingy", f"look: {values}")
	check(values["display.shadow_resolution"] == defaults["display.shadow_resolution"] and
		values["display.doors_block_light"] == "true" and values["display.scoreboard_background"] == "true",
		f"look: the defaults changed: {values}")
	check(len(lines) == 1 and lines[0].startswith("look: at=boot look=chupathingy "), f"look: boot {lines}")
	check("(" not in lines[0], f"look: the default look marks a knob: {lines[0]}")
	check({"shadows", "lighting", "scoreboard_panel"} <= set(look_knobs(lines[0])), f"look: {lines[0]}")
	_, output = case.run("look")
	summary = re.search(r"^look_summary=(.*)$", output, re.M).group(1)
	check(f"log: look: at=map {summary}" in output and summary == lines[0][len("look: at=boot "):],
		f"look: map line {output}")
	check("look_value.display.shadow_resolution=(none)" in output, f"look: values {output}")

	# xbox, with the doors set by hand
	case = Case(program, directory / "look_xbox")
	set_look_file(case, kind, {"display.preset": '"xbox"', "display.doors_block_light": "true"})
	values, output = case.get(*LOOK_SETTINGS, "display.light_effects", "display.particle_limit")
	# (a console that draws the maps' own text and HUD, HALO_CONSOLE_NO_HIRES,
	# and has no Light effects: the look leaves those as they are)
	hires = "true" if kind == "console" else "false"
	check(values["display.preset"] == "xbox" and values["display.shadow_resolution"] == "128" and
		values["display.scoreboard_background"] == "false" and values["display.high_res_hud"] == hires and
		values["display.high_res_text"] == hires and values["display.hud_safe_zone"] == "xbox", f"look/xbox: {values}")
	check(values["display.doors_block_light"] == "true", f"look/xbox: the player's doors lost: {values}")
	check(values["display.particle_limit"] == defaults.get("display.particle_limit", "4096"), f"look/xbox: {values}")
	# (Light effects are the desktop's alone)
	if kind not in ("android", "console"):
		check(values["display.light_effects"] == "off", f"look/xbox: {values}")
	knobs = look_knobs(look_lines(output)[0])
	check(knobs["look"] == ("xbox", "") and knobs["shadows"] == ("128", "(look)") and
		# (the level the preset gives, though the doors set by hand differ)
		knobs["lighting"] == ("xbox", "(look)") and
		knobs["scoreboard_panel"] == ("false", "(look)"),
		f"look/xbox: {knobs}")
	tuning = tuning_knobs(next(line for line in tuning_lines(output) if line.startswith("tuning: at=boot")))
	check(tuning["shadows"] == ("128", "(look)"), f"look/xbox: tuning says {tuning}")
	_, output = case.run("look")
	check("look_value.display.shadow_resolution=128" in output and "look_value.display.particle_limit=(none)" in output,
		f"look/xbox: values {output}")
	# (the file is left as the player wrote it)
	check("\nshadow_resolution" not in case.text(), "look/xbox: the look's value written to the file")

	# changed in the menus, then reset: change lines, the hand value kept
	case = Case(program, directory / "look_change")
	_, output = case.run("write", "display.preset", "xbox")
	lines = look_lines(output)
	check("look: change look=chupathingy->xbox" in lines, f"look/change: {lines}")
	check("look: change scoreboard_panel=true->false(look)" in lines, f"look/change: {lines}")
	check(f"look: change shadows={defaults['display.shadow_resolution']}->128(look)" in lines, f"look/change: {lines}")
	_, output = case.run("write", "display.scoreboard_background", "true")
	check("look: change scoreboard_panel=false->true(hand)" in look_lines(output), f"look/hand: {look_lines(output)}")
	_, output = case.run("reset", "display.preset")
	lines = look_lines(output)
	check("look: change look=xbox->chupathingy" in lines, f"look/reset: {lines}")
	values, _ = case.get(*LOOK_SETTINGS)
	check(values["display.preset"] == "chupathingy" and values["display.scoreboard_background"] == "true" and
		values["display.shadow_resolution"] == defaults["display.shadow_resolution"], f"look/reset: {values}")
	# (the hand value, reset, follows the look again)
	case.run("write", "display.preset", "xbox")
	_, output = case.run("reset", "display.scoreboard_background")
	check("look: change scoreboard_panel=true->false(look)" in look_lines(output), f"look/reset: {look_lines(output)}")

	# Performance comes first: its shadows under the build's own look
	case = Case(program, directory / "look_potato")
	set_look_file(case, kind, {"display.preset": '"performance"'})
	values, output = case.get("display.shadow_resolution")
	check(values["display.shadow_resolution"] == "128", f"look/potato: {values}")
	check(look_knobs(look_lines(output)[0])["shadows"] == ("128", "(tuning)"), f"look/potato: {look_lines(output)}")

	# not a look: the default, said once; the file kept
	case = Case(program, directory / "look_bad")
	set_look_file(case, kind, {"display.preset": '"retro"'})
	values, output = case.get("display.preset", "display.scoreboard_background")
	check(values["display.preset"] == "chupathingy" and values["display.scoreboard_background"] == "true",
		f"look/bad: {values}")
	check(sum('display.preset = "retro"' in line for line in output.splitlines()) == 1, f"look/bad: {output}")
	check('preset = "retro"' in case.text(), "look/bad: the file was changed")

	# the environment
	case = Case(program, directory / "look_environment")
	values, _ = case.run("get", "display.preset", "display.shadow_resolution", "display.scoreboard_background",
		environment_extra={"HALO_LOOK": "xbox", "HALO_SCOREBOARD_BACKGROUND": "true"})
	check(values["display.preset"] == "xbox" and values["display.shadow_resolution"] == "128" and
		values["display.scoreboard_background"] == "true", f"look/environment: {values}")


def old_preset_file(case, kind, look=None, tuning=None, knobs=None):
	"""A file as v0.9.2 wrote it: display.look and tuning.preset (retired
	for display.preset) with values, and knobs set by hand."""
	text = fresh_file(case, kind)
	text = re.sub(r"^# preset = .*\n", "", text, count=1, flags=re.M)
	if look:
		text = text.replace("\n[display]\n", f'\n[display]\n# How the game looks.\nlook = "{look}"\n', 1)
	if tuning:
		text = text.replace("\n[tuning]\n", f'\n[tuning]\n# Several of the costliest settings at once.\npreset = "{tuning}"\n', 1)
	for name, value in (knobs or {}).items():
		key = name.split(".", 1)[1]
		text, count = re.subn(rf"^# {key} = .*$", f"{key} = {value}", text, count=1, flags=re.M)
		check(count == 1, f"preset/old: no {name} line to set")
	case.path.write_text(text)


def test_preset_from_older_files(program, directory, defaults, kind):
	"""display.look and tuning.preset (until v0.9.3) are display.preset now:
	look "xbox" is Xbox; tuning.preset "potato" is Performance, over the
	look; "lan-party" and "retail" leave the look's; a knob set by hand stays
	set (the PRESET row then shows CUSTOM); the old lines are taken out once,
	and the next start changes nothing."""
	if kind == "server":
		return
	cases = (
		("xbox", "xbox", None, {}, "xbox", "xbox"),
		("potato", None, "potato", {}, "performance", "performance"),
		("lan_party", None, "lan-party", {}, "chupathingy", "chupathingy"),
		("retail", "chupathingy", "retail", {}, "chupathingy", "chupathingy"),
		("xbox_potato", "xbox", "potato", {}, "performance", "custom"),
		("hand", None, "potato", {"display.particle_limit": "3000"}, "performance", "custom"),
		("xbox_hand", "xbox", "lan-party", {"display.doors_block_light": "true"}, "xbox", "custom"),
	)
	for name, look, tuning, knobs, preset, shown in cases:
		case = Case(program, directory / f"preset_old_{name}")
		old_preset_file(case, kind, look, tuning, knobs)
		values, output = case.get("display.preset", *knobs)
		check(values["display.preset"] == preset, f"preset/old/{name}: {values}")
		for knob, value in knobs.items():
			check(values[knob] == value, f"preset/old/{name}: the player's {knob} lost: {values}")
		check("unknown setting" not in output, f"preset/old/{name}: {output}")
		text = case.text()
		check(not re.search(r"^#? ?look = ", text, re.M), f"preset/old/{name}: display.look left in the file")
		check(len(re.findall(r"^#? ?preset = ", text, re.M)) == 1, f"preset/old/{name}: preset lines {re.findall(r'^.*preset = .*$', text, re.M)}")
		check(("\npreset = " in text) == (preset != "chupathingy"), f"preset/old/{name}: {re.findall(r'^.*preset = .*$', text, re.M)}")
		section = text[text.index("\n[display]\n"):]
		section = section[:section.index("\n[", 1)]
		check("preset = " in section, f"preset/old/{name}: display.preset not in [display]")
		_, output = case.run("preset")
		check(f"preset_shown={shown}" in output, f"preset/old/{name}: shown {output}")
		case.get("display.preset")
		check(case.text() == text, f"preset/old/{name}: the file changed on the next start")


def test_preset_xbox_and_potato(program, directory, defaults, kind):
	"""An older file with both display.look "xbox" and tuning.preset
	"potato" keeps every setting what the two gave together: Performance's
	value where it set one (it came first), the Xbox look's for the rest,
	these written as the player's own, so the PRESET row shows CUSTOM. A
	setting the player set stays theirs, and the next start changes
	nothing."""
	if kind == "server":
		return
	case = Case(program, directory / "preset_xbox")
	set_look_file(case, kind, {"display.preset": '"xbox"'})
	_, output = case.run("preset")
	names = re.findall(r"^preset_setting=(.*)$", output, re.M)
	xbox, _ = case.get(*names)
	case = Case(program, directory / "preset_performance")
	set_look_file(case, kind, {"display.preset": '"performance"'})
	performance, _ = case.get(*names)
	_, output = case.run("tuning")
	sets = set(re.findall(r"^performance\.([a-z_.]+)=", output, re.M))
	for hand in ({}, {"display.doors_block_light": "true"}):
		case = Case(program, directory / f"preset_xbox_potato{'_hand' if hand else ''}")
		old_preset_file(case, kind, "xbox", "potato", hand)
		values, _ = case.get("display.preset", *names)
		for name in names:
			wanted = hand.get(name) or (performance[name] if name in sets else xbox[name])
			# (the lighting's settings are kept one by one; the level is
			# Performance's, never written: LIGHTING shows the one they make)
			if name == "display.lighting":
				wanted = performance[name]
			check(values[name] == wanted, f"preset/xbox_potato: {name} is {values[name]}, not {wanted} ({values})")
		check(values["display.preset"] == "performance", f"preset/xbox_potato: {values}")
		_, output = case.run("preset")
		check("preset_shown=custom" in output, f"preset/xbox_potato: shown {output}")
		text = case.text()
		check(re.search(r'^hud_safe_zone = "xbox"$', text, re.M), f"preset/xbox_potato: not written as the player's")
		check(not re.search(r"^lighting = ", text, re.M), "preset/xbox_potato: the lighting's level written")
		_, output = case.run("lighting")
		# (the doors by hand: CUSTOM, or Enhanced where there are no Light effects)
		shown = "xbox" if not hand else "custom" if "lighting_knob=display.light_effects" in output else "enhanced"
		check(f"lighting_shown={shown}" in output, f"preset/xbox_potato: {output}")
		check(re.search(r"^doors_block_light = %s$" % ("true" if hand else "false"), text, re.M),
			f"preset/xbox_potato: the doors not kept")
		check(not re.search(r"^shadow_resolution = ", text, re.M), "preset/xbox_potato: Performance's shadows written")
		check(not re.search(r"^#? ?look = ", text, re.M), "preset/xbox_potato: display.look left in the file")
		case.get("display.preset")
		check(case.text() == text, "preset/xbox_potato: the file changed on the next start")


def xbox_potato_values(program, directory, kind):
	"""The settings a preset sets on this build, and the values display.look
	"xbox" with tuning.preset "potato" gave them (until v0.9.3): Performance's
	where it set one, the Xbox look's for the rest."""
	case = Case(program, directory / "xbox_potato_xbox")
	set_look_file(case, kind, {"display.preset": '"xbox"'})
	_, output = case.run("preset")
	names = re.findall(r"^preset_setting=(.*)$", output, re.M)
	xbox, _ = case.get(*names)
	case = Case(program, directory / "xbox_potato_performance")
	set_look_file(case, kind, {"display.preset": '"performance"'})
	performance, _ = case.get(*names)
	_, output = case.run("tuning")
	sets = set(re.findall(r"^performance\.([a-z_.]+)=", output, re.M))
	return names, {name: performance[name] if name in sets else xbox[name] for name in names}


def test_preset_environment(program, directory, defaults, kind):
	"""HALO_LOOK and HALO_TUNING_PRESET (until v0.9.3) give what they gave:
	the two together keep the Xbox look's settings under Performance, whether
	the look comes from the environment or the file; HALO_TUNING_PRESET's
	other words ("retail", "lan-party") change nothing; HALO_PRESET wins."""
	if kind == "server":
		return
	names, wanted = xbox_potato_values(program, directory / "environment", kind)
	for name, look, environment in (("both", None, {"HALO_LOOK": "xbox", "HALO_TUNING_PRESET": "potato"}),
		("file_look", "xbox", {"HALO_TUNING_PRESET": "potato"}), ("file_potato", None, {"HALO_LOOK": "xbox"})):
		case = Case(program, directory / f"environment_{name}")
		old_preset_file(case, kind, look, "potato" if name == "file_potato" else None)
		# (the older file read once first: the environment then changes nothing in it)
		case.get("display.preset")
		text = case.text()
		values, _ = case.run("get", "display.preset", *names, environment_extra=environment)
		check(values["display.preset"] == "performance", f"preset/environment/{name}: {values}")
		for setting in names:
			# (the lighting's settings are kept one by one, for this run only:
			# the level stays the file's)
			if setting == "display.lighting":
				continue
			check(values[setting] == wanted[setting],
				f"preset/environment/{name}: {setting} is {values[setting]}, not {wanted[setting]} ({values})")
		check(case.text() == text, f"preset/environment/{name}: the file was changed")
	for word in ("retail", "lan-party"):
		for look in (None, "xbox"):
			case = Case(program, directory / f"environment_{word}_{look}")
			old_preset_file(case, kind, look)
			before, _ = case.get("display.preset", *names)
			values, _ = case.run("get", "display.preset", *names, environment_extra={"HALO_TUNING_PRESET": word})
			check(values == before, f"preset/environment/{word}/{look}: {before} -> {values}")
	case = Case(program, directory / "environment_preset_wins")
	fresh_file(case, kind)
	values, _ = case.run("get", "display.preset", environment_extra={"HALO_PRESET": "chupathingy",
		"HALO_LOOK": "xbox", "HALO_TUNING_PRESET": "potato"})
	check(values["display.preset"] == "chupathingy", f"preset/environment/preset_wins: {values}")


def test_old_chupathingy_potato(program, directory, kind):
	"""On a build whose own look is the Xbox's (the original Xbox, the Xbox
	360, the Wii U), an older file with display.look "chupathingy" and
	tuning.preset "potato" keeps the Chupathingy look's settings under
	Performance (written as the player's: the PRESET row shows CUSTOM)."""
	case = Case(program, directory / "chupathingy_potato_chupathingy")
	if kind == "xbox":
		case.path = case.folder / "d:\\config.toml"
	set_look_file(case, kind, {"display.preset": '"chupathingy"'})
	_, output = case.run("preset")
	names = re.findall(r"^preset_setting=(.*)$", output, re.M)
	chupathingy, _ = case.get(*names)
	_, output = case.run("tuning")
	sets = set(re.findall(r"^performance\.([a-z_.]+)=", output, re.M))
	case = Case(program, directory / "chupathingy_potato")
	if kind == "xbox":
		case.path = case.folder / "d:\\config.toml"
	old_preset_file(case, kind, "chupathingy", "potato")
	values, _ = case.get("display.preset", *names)
	check(values["display.preset"] == "performance", f"{kind}/chupathingy_potato: {values}")
	# (the lighting's settings are kept one by one; the level is the preset's,
	# never written: config_lighting_shown shows the one they make)
	kept = [name for name in names if name not in sets and name != "display.lighting"]
	check("display.scoreboard_background" in kept, f"{kind}/chupathingy_potato: {kept}")
	for name in kept:
		check(values[name] == chupathingy[name],
			f"{kind}/chupathingy_potato: {name} is {values[name]}, not {chupathingy[name]} ({values})")
	_, output = case.run("preset")
	check("preset_shown=custom" in output, f"{kind}/chupathingy_potato: shown {output}")
	text = case.text()
	check(re.search(r"^scoreboard_background = true$", text, re.M), f"{kind}/chupathingy_potato: not written as the player's")
	check(not re.search(r"^lighting = ", text, re.M), f"{kind}/chupathingy_potato: the lighting's level written")
	case.get("display.preset")
	check(case.text() == text, f"{kind}/chupathingy_potato: the file changed on the next start")


def test_steamlink_preset(program, directory):
	"""The Steam Link starts at Performance. A file from before (display.look
	and tuning.preset at their defaults) keeps Chupathingy and is asked once:
	"use the new settings" lets it follow Performance, "keep mine" writes
	Chupathingy; either way the question never comes again. A file that
	named a look or a potato preset keeps it and is not asked."""
	case = Case(program, directory / "steamlink_new")
	text = fresh_file(case, "steamlink")
	check('\n# preset = "performance"\n' in text, "steamlink: Performance not in a new file")
	values, _ = case.get("display.preset", "display.particle_limit")
	check(values["display.preset"] == "performance" and values["display.particle_limit"] == "1024",
		f"steamlink: new file {values}")
	check(pending(case)[0] == 0, "steamlink: a new file asked")
	for answer in ("new", "keep"):
		case = Case(program, directory / f"steamlink_old_{answer}")
		text = fresh_file(case, "steamlink")
		# (as v0.9.2 wrote it: display.look and tuning.preset commented out at
		# their defaults, no display.preset, answered for its own question)
		text = re.sub(r"^# How the game looks and what it costs.*?\n# preset = [^\n]*\n", "", text, count=1, flags=re.M | re.S)
		text = text.replace("\n[display]\n", '\n[display]\n# How the game looks.\n# look = "chupathingy"\n', 1)
		text = text.replace("\n[tuning]\n", '\n[tuning]\n# Several of the costliest settings at once.\n# preset = "retail"\n', 1)
		text = re.sub(r"^# defaults_answered = .*$", "defaults_answered = 11", text, flags=re.M)
		check("preset = \"performance\"" not in text, "steamlink: the old file has display.preset")
		case.path.write_text(text)
		values, _ = case.get("display.preset", "display.particle_limit")
		check(values["display.preset"] == "chupathingy" and values["display.particle_limit"] != "1024",
			f"steamlink/{answer}: changed before the answer: {values}")
		count, output = pending(case)
		check(count == 1 and "The Performance preset" in output, f"steamlink/{answer}: asked {output}")
		# (asked again at the next start until answered)
		check(pending(case)[0] == 1, f"steamlink/{answer}: the question lost before the answer")
		case.run("answer", answer)
		values, _ = case.get("display.preset", "display.particle_limit")
		wanted = "performance" if answer == "new" else "chupathingy"
		check(values["display.preset"] == wanted, f"steamlink/{answer}: {values}")
		check((values["display.particle_limit"] == "1024") == (answer == "new"), f"steamlink/{answer}: {values}")
		text = case.text()
		check(re.search(rf"^defaults_answered = {GENERATION}$", text, re.M), f"steamlink/{answer}: the answer is not written")
		check(bool(re.search(r'^preset = "chupathingy"$', text, re.M)) == (answer == "keep"),
			f"steamlink/{answer}: preset lines {re.findall(r'^.*preset = .*$', text, re.M)}")
		check(pending(case)[0] == 0, f"steamlink/{answer}: asked again")
	# (Performance mode was no look's until v0.9.3: a file with the Xbox look
	# keeps it on, written as the player's, and the PRESET row shows CUSTOM)
	for name, look, tuning, preset, shown in (("xbox", "xbox", None, "xbox", "custom"),
		("xbox_lan_party", "xbox", "lan-party", "xbox", "custom"), ("xbox_potato", "xbox", "potato", "performance", "custom"),
		("potato", None, "potato", "performance", "performance")):
		for answered in (None, "11"):
			case = Case(program, directory / f"steamlink_chosen_{name}_{answered}")
			old_preset_file(case, "steamlink", look, tuning)
			if answered:
				case.path.write_text(re.sub(r"^# defaults_answered = .*$", f"defaults_answered = {answered}", case.text(), flags=re.M))
			values, _ = case.get("display.preset", "display.performance_mode")
			check(values["display.preset"] == preset and values["display.performance_mode"] == "true",
				f"steamlink/{name}: {values}")
			check(pending(case)[0] == 0, f"steamlink/{name}: asked")
			_, output = case.run("preset")
			check(f"preset_shown={shown}" in output, f"steamlink/{name}: shown {output}")
			text = case.text()
			check(bool(re.search(r"^performance_mode = true$", text, re.M)) == (preset == "xbox"),
				f"steamlink/{name}: performance_mode lines {re.findall(r'^.*performance_mode = .*$', text, re.M)}")
			case.get("display.preset")
			check(case.text() == text, f"steamlink/{name}: the file changed on the next start")
	# (and the same for HALO_LOOK, display.look's variable until v0.9.3)
	for environment, preset in (({"HALO_LOOK": "xbox"}, "xbox"),
		({"HALO_LOOK": "xbox", "HALO_TUNING_PRESET": "potato"}, "performance")):
		case = Case(program, directory / f"steamlink_environment_{preset}")
		fresh_file(case, "steamlink")
		values, _ = case.run("get", "display.preset", "display.performance_mode", "display.hud_safe_zone",
			environment_extra=environment)
		check(values == {"display.preset": preset, "display.performance_mode": "true", "display.hud_safe_zone": "xbox"},
			f"steamlink/environment {environment}: {values}")


def lighting_lines(output):
	"""The log's lighting: lines, without the test's "log: "."""
	return [line[len("log: "):] for line in output.splitlines() if line.startswith("log: lighting:")]


def row_values(output):
	"""settings_rows_test's rows: key -> (shown, index now, index of the
	default, count), or None for a row not shown."""
	rows = {}
	for key, text in re.findall(r"^([a-z_]+\.[a-z_0-9]+)\.row=(.*)$", output, re.M):
		if text == "(hidden)":
			rows[key] = None
		else:
			shown, now, default, count = text.rsplit("|", 3)
			rows[key] = (shown, int(now), int(default), int(count))
	return rows


def test_rows_clips(program, directory, kind):
	"""CLIPS and CLIP LENGTH where the system has no encoder for clips (Linux
	without a VAAPI H.264 encoder, capture_clips_unavailable): UNAVAILABLE,
	with the note NOT ON THIS SYSTEM, and a step changes nothing; with one,
	as any toggle."""
	case = Case(program, directory / "rows_clips")
	fresh_file(case, kind)
	_, output = case.run("rows", "value", "clips.enabled", "clips.seconds", "note", "clips.enabled")
	rows = row_values(output)
	if rows.get("clips.enabled") is None:
		# (a build without clips: the consoles', the phones')
		return
	check(rows["clips.enabled"][0] == "OFF", f"rows/clips: {rows}")
	check("clips.enabled.note=|0" in output, f"rows/clips: {output}")
	unavailable = {"CLIPS_UNAVAILABLE": "1"}
	_, output = case.run("rows", "value", "clips.enabled", "clips.seconds", "note", "clips.enabled", "clips.seconds",
		environment_extra=unavailable)
	rows = row_values(output)
	check(rows["clips.enabled"][0] == "UNAVAILABLE" and rows["clips.seconds"][0] == "UNAVAILABLE",
		f"rows/clips unavailable: {rows}")
	check("clips.enabled.note=CLIPS: NOT AVAILABLE|1" in output and
		"clips.seconds.note=CLIPS: NOT AVAILABLE|1" in output, f"rows/clips unavailable: {output}")
	text = case.text()
	case.run("rows", "change", "clips.enabled", "1", environment_extra=unavailable)
	check(case.text() == text, "rows/clips unavailable: a step wrote the file")
	_, output = case.run("rows", "change", "clips.enabled", "1")
	check(row_values(output)["clips.enabled"][0] == "ON", f"rows/clips: {output}")


def test_rows_game_list(program, directory, kind):
	"""The setup screen's GAME LIST (launcher.game_list, its PLAY as rows or
	a shelf): LIST by default and nothing written for it, a step SHELF and
	the next LIST again, each written as its word; HALO_LAUNCHER_GAME_LIST
	decides for a run over the file, and a word it doesn't know is said in
	the log as the list. Only the builds with the setup screen have the row."""
	case = Case(program, directory / "rows_game_list")
	text = fresh_file(case, kind)
	values, commented = value_lines(text, "game_list")
	_, output = case.run("rows", "value", "launcher.game_list")
	rows = row_values(output)
	if rows.get("launcher.game_list") is None:
		check(kind in ("android", "console"), f"rows/game_list/{kind}: no GAME LIST row")
		return
	check(not values and commented == ['# game_list = "list"'], f"rows/game_list/{kind}: new file has {values} {commented}")
	shown, now, default, count = rows["launcher.game_list"]
	check(shown == "LIST" and now == default and count == 2, f"rows/game_list/{kind}: {rows}")
	_, output = case.run("rows", "change", "launcher.game_list", "1")
	check(row_values(output)["launcher.game_list"][0] == "SHELF", f"rows/game_list/{kind}: step: {output}")
	check(value_lines(case.text(), "game_list")[0] == ['game_list = "shelf"'], f"rows/game_list/{kind}: not written")
	check(case.get("launcher.game_list")[0]["launcher.game_list"] == "shelf", f"rows/game_list/{kind}: not read back")
	values, _ = case.run("get", "launcher.game_list", environment_extra={"HALO_LAUNCHER_GAME_LIST": "list"})
	check(values["launcher.game_list"] == "list", f"rows/game_list/{kind}: the variable: {values}")
	_, output = case.run("rows", "change", "launcher.game_list", "1")
	check(row_values(output)["launcher.game_list"][0] == "LIST", f"rows/game_list/{kind}: step back: {output}")
	check(value_lines(case.text(), "game_list")[0] == ['game_list = "list"'], f"rows/game_list/{kind}: back not written")
	# (another word: said in the log, and PLAY stays the list, launcher.c's shelf_shown)
	case.path.write_text(case.text().replace('game_list = "list"', 'game_list = "grid"'))
	_, output = case.get("launcher.game_list")
	check('launcher.game_list = "grid" is not "list" or "shelf"; using "list"' in output,
		f"rows/game_list/{kind}: an unknown word: {output}")


def test_rows_title_override(program, directory, kind):
	"""A setting a title holds for the session (title_overrides.c's table,
	config_override): ANTI-ALIASING shows the value in effect, can't be
	stepped, chosen, accepted or reset meanwhile, says why in its note, and
	config.toml is never written; cleared, the player's value is back."""
	case = Case(program, directory / "rows_title_override")
	fresh_file(case, kind)
	case.path.write_text(case.text().replace('# anti_aliasing = ', 'anti_aliasing = "msaa4x"\n# anti_aliasing = ', 1))
	text = case.text()
	_, output = case.run("rows", "value", "display.anti_aliasing")
	rows = row_values(output)
	if rows.get("display.anti_aliasing") is None:
		# (a build without the row: the consoles')
		return
	check(rows["display.anti_aliasing"][0] == "MSAA 4X", f"rows/title override: {rows}")
	_, output = case.run("rows", "override", "display.anti_aliasing", "off", "OFF IN SPV3 ON THIS RENDERER",
		"change", "display.anti_aliasing", "1", "choose", "display.anti_aliasing", "1",
		"page", "display.anti_aliasing:2:0", "reset", "display.anti_aliasing", "note", "display.anti_aliasing")
	rows = row_values(output)
	check(rows["display.anti_aliasing"][0] == "OFF", f"rows/title override: {output}")
	check("display.anti_aliasing.accept=0" in output and "choose=0" in output, f"rows/title override: {output}")
	check("display.anti_aliasing.note=ANTI-ALIASING: OFF IN SPV3 ON THIS RENDERER|1" in output,
		f"rows/title override: {output}")
	check(case.text() == text, "rows/title override: config.toml was written")
	_, output = case.run("rows", "override", "display.anti_aliasing", "off", "OFF IN SPV3 ON THIS RENDERER",
		"clear", "display.anti_aliasing", "note", "display.anti_aliasing")
	check(row_values(output)["display.anti_aliasing"][0] == "MSAA 4X", f"rows/title override cleared: {output}")
	check("display.anti_aliasing.note=|0" in output, f"rows/title override cleared: {output}")


def test_rows_preset_accept(program, directory, kind):
	"""A page of the Chupathingy menus accepted (menu_screens.c: each value
	changed written with settings_row_choose, PRESET first) writes a preset's
	level as the pages of widgets do: LIGHTING's after PRESET even where the
	row shows it already, and its default too (Enhanced under Performance),
	so the level picked is the player's and comes before the preset's.
	CUSTOM writes nothing."""
	def case_with(name, values):
		case = Case(program, directory / f"accept_{name}")
		if kind == "xbox":
			case.path = case.folder / "d:\\config.toml"
		if values:
			set_look_file(case, kind, values)
		else:
			fresh_file(case, kind)
		return case

	def file_values(case, *keys):
		text = case.text()
		return {key: dict(re.findall(r"^([a-z_]+) = (.*)$", text, re.M)).get(key.split(".", 1)[1]) for key in keys}

	case = case_with("fresh", None)
	_, output = case.run("rows", "value", "display.preset", "display.lighting")
	rows = row_values(output)
	check(rows["display.preset"] and rows["display.lighting"], f"accept: rows {rows}")
	xbox = 0
	# (PRESET XBOX, then LIGHTING XBOX: both written)
	_, output = case.run("rows", "choose", "display.preset", str(xbox), "choose", "display.lighting", str(xbox))
	check(output.count("choose=1") == 2, f"accept/xbox+xbox: {output}")
	check(file_values(case, "display.preset", "display.lighting") == {"display.preset": '"xbox"',
		"display.lighting": '"xbox"'}, f"accept/xbox+xbox: {file_values(case, 'display.preset', 'display.lighting')}")
	# (Performance's file, LIGHTING ENHANCED, the default: written, and shown)
	case = case_with("performance", {"display.preset": '"performance"'})
	_, output = case.run("rows", "value", "display.lighting")
	enhanced = row_values(output)["display.lighting"][2]
	# (CUSTOM where Performance turns the light effects off: not on the
	# consoles, which have none)
	custom = row_values(output)["display.lighting"][0] == "CUSTOM"
	check(custom == (kind in ("desktop", "desktop_glow", "desktop32", "steamlink", "android")),
		f"accept/performance: {output}")
	_, output = case.run("rows", "choose", "display.lighting", str(enhanced))
	check("choose=1" in output and row_values(output)["display.lighting"][0] == "ENHANCED", f"accept/enhanced: {output}")
	check(file_values(case, "display.lighting")["display.lighting"] == '"enhanced"', f"accept/enhanced: {case.text()}")
	_, output = case.run("rows", "value", "display.preset", "display.lighting")
	# (and PRESET then CUSTOM where the level changed a setting
	# Performance sets: the level picked comes before Performance's)
	check(row_values(output)["display.lighting"][0] == "ENHANCED" and
		row_values(output)["display.preset"][0] == ("CUSTOM" if custom else "PERFORMANCE"),
		f"accept/enhanced next start: {output}")
	# (XBOX's file, a setting it sets put back at its default by hand: the
	# default written, not reset to XBOX's value, and PRESET then CUSTOM)
	case = case_with("xbox_hand", {"display.preset": '"xbox"'})
	_, hand = case.run("rows", "value", "display.preset", "display.shadow_resolution")
	shadows = row_values(hand).get("display.shadow_resolution")
	if shadows and row_values(hand)["display.preset"][0] == "XBOX" and shadows[1] != shadows[2]:
		_, hand = case.run("rows", "page", f"display.shadow_resolution:{shadows[2]}:0")
		check("display.shadow_resolution.accept=1" in hand and
			file_values(case, "display.shadow_resolution")["display.shadow_resolution"] is not None,
			f"accept/xbox by hand: {hand} {case.text()}")
		# (and so at the next start)
		_, hand = case.run("rows", "value", "display.preset", "display.shadow_resolution")
		check(row_values(hand)["display.shadow_resolution"][1] == shadows[2] and
			row_values(hand)["display.preset"][0] == "CUSTOM", f"accept/xbox by hand, next start: {hand}")
		# (and DEFAULTS' (defaulted): back to following XBOX)
		_, hand = case.run("rows", "page", f"display.shadow_resolution:{shadows[2]}:1", "value",
			"display.preset", "display.shadow_resolution")
		check("display.shadow_resolution.accept=2" in hand and
			row_values(hand)["display.preset"][0] == "XBOX", f"accept/xbox defaulted: {hand}")
	# (CUSTOM: nothing written)
	case = case_with("custom", None)
	before = case.text()
	_, output = case.run("rows", "choose", "display.lighting", str(row_values(output)["display.lighting"][3] - 1),
		"choose", "display.preset", "3")
	check(output.count("choose=0") == 2 and case.text() == before, f"accept/custom: {output}")
HDR_KEYS = ("display.hdr", "display.hdr_output")


def hdr_lines(text):
	"""The file's lines that set display.hdr or display.hdr_output."""
	return re.findall(r"^hdr(?:_output)? = .*$", text, re.M)


def test_hdr_row(program, directory, defaults, kind):
	"""The HDR row reads display.hdr and display.hdr_output as one setting:
	OFF without display.hdr (display.hdr_output alone does nothing), TONE
	MAPPED with it, HDR DISPLAY with both. Nothing is written for it as the
	game starts, so a file of any version keeps both settings as they are,
	and a change after the first start (the file edited, HALO_HDR,
	HALO_HDR_OUTPUT) shows at once. Choosing a level writes display.hdr, and
	display.hdr_output only where the level needs it changed. Builds without
	HDR (Android) have no row."""
	case = Case(program, directory / "hdr")
	text = fresh_file(case, kind)
	_, output = case.run("hdr")
	if "\n# hdr = " not in text:
		check("hdr_shown=(none)" in output, f"hdr/{kind}: {output}")
		return
	check("hdr_shown=off" in output, f"hdr: new file {output}")
	expected = {("false", "false"): "off", ("false", "true"): "off", ("true", "false"): "tone_mapped",
		("true", "true"): "hdr_display"}
	for number, (hdr, output_value) in enumerate(itertools.product((None, "false", "true"), repeat=2)):
		case = Case(program, directory / f"hdr_{number}")
		set_look_file(case, kind, {name: value for name, value in zip(HDR_KEYS, (hdr, output_value)) if value})
		before = hdr_lines(case.text())
		_, output = case.run("hdr")
		shown = expected[(hdr or "false", output_value or "false")]
		label = f"hdr/{hdr}/{output_value}"
		check(f"hdr_shown={shown}" in output, f"{label}: {output}")
		# (three starts: the file's lines as they were)
		for _ in range(3):
			case.get(*HDR_KEYS)
			check(hdr_lines(case.text()) == before, f"{label}: written {hdr_lines(case.text())} from {before}")
		# (changed after the first start: the file edited, then the environment)
		for edited in itertools.product(("false", "true"), repeat=2):
			text = case.text()
			for name, value in zip(HDR_KEYS, edited):
				key = name.split(".", 1)[1]
				text, count = re.subn(rf"^#? ?{key} = .*$", f"{key} = {value}", text, count=1, flags=re.M)
				check(count == 1, f"{label}: no {name} line")
			case.path.write_text(text)
			_, output = case.run("hdr")
			check(f"hdr_shown={expected[edited]}" in output, f"{label}: edited {edited} {output}")
			for environment in itertools.product(("false", "true"), repeat=2):
				_, output = case.run("hdr", environment_extra=dict(zip(("HALO_HDR", "HALO_HDR_OUTPUT"), environment)))
				check(f"hdr_shown={expected[environment]}" in output, f"{label}: environment {environment} {output}")
			check(hdr_lines(case.text()) == [f"{name.split('.', 1)[1]} = {value}" for name, value in zip(HDR_KEYS, edited)],
				f"{label}: {edited} written {hdr_lines(case.text())}")
	# a level chosen, from each file
	writes = {"off": {"display.hdr": "false"}, "tone_mapped": {"display.hdr": "true", "display.hdr_output": "false"},
		"hdr_display": {"display.hdr": "true", "display.hdr_output": "true"}}
	for number, ((hdr, output_value), level) in enumerate(itertools.product(
		itertools.product((None, "false", "true"), repeat=2), writes)):
		case = Case(program, directory / f"hdr_choose_{number}")
		set_look_file(case, kind, {name: value for name, value in zip(HDR_KEYS, (hdr, output_value)) if value})
		_, output = case.run("hdr", level)
		label = f"hdr/choose/{hdr}/{output_value}/{level}"
		check(f"hdr_shown={level}" in output and "choose failed" not in output, f"{label}: {output}")
		values, _ = case.get(*HDR_KEYS)
		check(all(values[name] == value for name, value in writes[level].items()), f"{label}: {values}")
		# (display.hdr_output written only where the level changes it)
		lines = hdr_lines(case.text())
		output_line = [line for line in lines if line.startswith("hdr_output = ")]
		if output_value is None and level != "hdr_display":
			check(not output_line, f"{label}: {lines}")
		elif level == "off":
			check(output_line == ([f"hdr_output = {output_value}"] if output_value else []), f"{label}: {lines}")
	_, output = Case(program, directory / "hdr_choose_0").run("hdr", "bright")
	check("choose failed" in output, f"hdr/choose/bright: {output}")


OPENSAUCE_OLD = ("display.opensauce_post_processing", "display.opensauce_shaders")


def with_lines(text, values):
	"""text with values written in their section: in place of the key's line
	(commented or not), else at the section's top, as an older file has them."""
	for name, value in values.items():
		section, key = name.split(".", 1)
		head, separator, rest = text.partition(f"\n[{section}]\n")
		check(separator, f"no [{section}]")
		body, next_section, tail = rest.partition("\n[")
		body, count = re.subn(rf"^#? ?{key} = .*$", f"{key} = {value}", body, count=1, flags=re.M)
		if not count:
			body = f"{key} = {value}\n" + body
		text = head + separator + body + next_section + tail
	return text


def test_opensauce_effects(program, directory, defaults, kind):
	"""display.opensauce_effects, one setting both renderers read: true by
	default, its own value once set. While it isn't, an older file's (or the
	environment's) display.opensauce_post_processing or
	display.opensauce_shaders false turns the effects off, and nothing is
	written for it. The older two are left out of a new file and never added
	to an older one."""
	case = Case(program, directory / "opensauce")
	text = fresh_file(case, kind)
	_, output = case.run("opensauce")
	if "\n# opensauce_effects = " not in text:
		check("opensauce_" not in text, f"opensauce/{kind}: {text}")
		return
	check("opensauce_effects=1" in output, f"opensauce: new file {output}")
	check("opensauce_post_processing" not in text and "opensauce_shaders" not in text, "opensauce: older keys in a new file")
	states = (None, "false", "true")
	for number, (new, post, shaders) in enumerate(itertools.product(states, repeat=3)):
		values = {name: value for name, value in zip(("display.opensauce_effects",) + OPENSAUCE_OLD, (new, post, shaders))
			if value}
		label = f"opensauce/{new}/{post}/{shaders}"
		case = Case(program, directory / f"opensauce_{number}")
		case.path.write_text(with_lines(text, values))
		before = case.text()
		want = new == "true" if new else (post != "false" and shaders != "false")
		for _ in range(3):
			_, output = case.run("opensauce")
			check(f"opensauce_effects={int(want)}" in output, f"{label}: {output}")
			check(case.text() == before, f"{label}: written")
		# (the environment, over the file)
		for variable, value in itertools.product(("HALO_OPENSAUCE_EFFECTS", "HALO_OPENSAUCE_POST_PROCESSING",
			"HALO_OPENSAUCE_SHADERS"), ("false", "true")):
			_, output = case.run("opensauce", environment_extra={variable: value})
			if variable == "HALO_OPENSAUCE_EFFECTS":
				expected = value == "true"
			elif new:
				expected = want
			else:
				olds = {"HALO_OPENSAUCE_POST_PROCESSING": post, "HALO_OPENSAUCE_SHADERS": shaders}
				olds[variable] = value
				expected = all(old != "false" for old in olds.values())
			check(f"opensauce_effects={int(expected)}" in output, f"{label}: {variable}={value} {output}")
		# (changed after the first start: the new one written, as its row
		# does; then an older one edited, which no longer matters)
		for value in ("false", "true"):
			_, output = case.run("write", "display.opensauce_effects", value)
			_, output = case.run("opensauce")
			check(f"opensauce_effects={int(value == 'true')}" in output, f"{label}: written {value} {output}")
		case.path.write_text(with_lines(case.text(), {OPENSAUCE_OLD[0]: "false"}))
		_, output = case.run("opensauce")
		check("opensauce_effects=1" in output, f"{label}: older edited over the new {output}")
		check(not any(f"\n{name.split('.', 1)[1]} = " in case.text() for name in OPENSAUCE_OLD[1:]) or shaders,
			f"{label}: older written")


def test_rows_opensauce(program, directory, kind):
	"""OPENSAUCE EFFECTS, the Guide's one row for display.opensauce_effects:
	it shows what is drawn (OFF for an older file with either older setting
	false), and a step writes display.opensauce_effects alone."""
	case = Case(program, directory / "rows_opensauce")
	text = fresh_file(case, kind)
	_, output = case.run("rows", "value", "display.opensauce_effects", *OPENSAUCE_OLD)
	rows = row_values(output)
	check(all(rows[name] is None for name in OPENSAUCE_OLD), f"rows/opensauce: older rows {rows}")
	if "\n# opensauce_effects = " not in text:
		check(rows["display.opensauce_effects"] is None, f"rows/opensauce/{kind}: {rows}")
		return
	check(rows["display.opensauce_effects"][:2] == ("ON", 1), f"rows/opensauce: {rows}")
	for name in OPENSAUCE_OLD:
		case.path.write_text(with_lines(text, {name: "false"}))
		_, output = case.run("rows", "value", "display.opensauce_effects")
		check(row_values(output)["display.opensauce_effects"][:2] == ("OFF", 0), f"rows/opensauce/{name}: {output}")
		_, output = case.run("rows", "change", "display.opensauce_effects", "1")
		check(row_values(output)["display.opensauce_effects"][:2] == ("ON", 1), f"rows/opensauce/{name}: {output}")
		check(f"\n{name.split('.', 1)[1]} = false" in case.text() and "\nopensauce_effects = true" in case.text(),
			f"rows/opensauce/{name}: {case.text()[:0]}written")
		_, output = case.run("opensauce")
		check("opensauce_effects=1" in output, f"rows/opensauce/{name}: {output}")


def playlist_of(case, environment=None):
	_, output = case.run("playlist", environment_extra=environment)
	return re.search(r"^playlist_downloads=(.*)$", output, re.M).group(1)


def test_playlist_downloads(program, directory, defaults, kind):
	"""A playlist's missing maps follow network.map_downloads (MAP DOWNLOADS)
	once it is set. While it isn't, an older file's
	network.playlist_downloads decides, as before; while both are set, the
	stricter (never, ask, always); nothing is written for either as the game
	starts, and HALO_NET_PLAYLIST_DOWNLOADS decides over both. MAP DOWNLOADS
	chosen or reset comments the older line out where it is.
	network.playlist_downloads is left out of a new file and never added to
	an older one."""
	case = Case(program, directory / "playlist")
	text = fresh_file(case, kind)
	check(not re.search(r"^#? ?playlist_downloads = ", text, re.M), f"playlist/{kind}: in a new file")
	if "\n# map_downloads = " not in text:
		return
	check(playlist_of(case) == "ask", "playlist: a new file's")
	words = (None, '"ask"', '"always"', '"never"')
	number = 0
	for downloads, playlist in itertools.product(words, words):
		values = {name: value for name, value in zip(("network.map_downloads", "network.playlist_downloads"),
			(downloads, playlist)) if value}
		label = f"playlist/{values}"
		case = Case(program, directory / f"playlist_{number}")
		number += 1
		case.path.write_text(with_lines(text, values))
		before = case.text()
		order = ("never", "ask", "always")
		if downloads and playlist:
			want = min(downloads.strip('"'), playlist.strip('"'), key=order.index)
		else:
			want = (downloads or playlist or '"ask"').strip('"')
		for _ in range(3):
			check(playlist_of(case) == want, f"{label}: {playlist_of(case)} not {want}")
			check(case.text() == before, f"{label}: written")
		# (the environment: HALO_NET_PLAYLIST_DOWNLOADS over both,
		# HALO_NET_MAP_DOWNLOADS over the file's)
		for word in ("always", "never"):
			check(playlist_of(case, {"HALO_NET_PLAYLIST_DOWNLOADS": word}) == word, f"{label}: HALO_NET_PLAYLIST_DOWNLOADS")
			check(playlist_of(case, {"HALO_NET_PLAYLIST_DOWNLOADS": word, "HALO_NET_MAP_DOWNLOADS": "ask"}) == word,
				f"{label}: both variables")
			expected = min(word, playlist.strip('"'), key=order.index) if playlist else word
			check(playlist_of(case, {"HALO_NET_MAP_DOWNLOADS": word}) == expected, f"{label}: HALO_NET_MAP_DOWNLOADS")
		check(case.text() == before, f"{label}: written by the environment")
		# (changed after the first start: the older one edited goes on counting
		# while network.map_downloads isn't set; MAP DOWNLOADS written, as its
		# row and Don't ask again do, decides; reset goes back to the older one)
		case.path.write_text(with_lines(case.text(), {"network.playlist_downloads": '"never"'}))
		check(playlist_of(case) == "never", f"{label}: edited")
		for word in ("always", "ask"):
			case.run("playlist", word)
			check(playlist_of(case) == word, f"{label}: chosen {word}")
			check(not re.search(r"^playlist_downloads = ", case.text(), re.M) and
				re.search(r'^# playlist_downloads = "ask"$', case.text(), re.M), f"{label}: older line after a choice")
		case.path.write_text(with_lines(case.text(), {"network.playlist_downloads": '"never"'}))
		case.run("playlist", "reset")
		check(playlist_of(case) == "ask" and not re.search(r"^(?:map|playlist)_downloads = ", case.text(), re.M),
			f"{label}: reset")


# (the builds with the setup screen, launcher.h's HALO_LAUNCHER: the game
# list's, not Android's, the server's, or a console's, with the game list or
# with its own screens)
LAUNCHER_KINDS = ("desktop", "desktop_glow", "desktop32", "steamlink")


def launcher_of(case, environment=None, *choice):
	_, output = case.run("launcher", *choice, environment_extra=environment)
	found = dict(re.findall(r"^launcher_([a-z]+)=(.*)$", output, re.M))
	return int(found["asks"]), found["named"], int(found["answered"])


def test_launcher_mode(program, directory, defaults, kind):
	"""How the game starts, with more than one way to play, is one setting,
	launcher.mode: "ask", or the mode to start in. While it isn't set, an
	older file's launcher.mode_choice and launcher.default_mode decide, as
	before (their variables over launcher.mode while HALO_LAUNCHER_MODE
	isn't set), and nothing is written for any of them as the game starts.
	A choice writes launcher.mode and comments the older lines out where
	they are. The older two are left out of a new file and never added to
	an older one; so is game.pack_menus where the setup screen picks the
	mode (it is set for the run there), while a build without it keeps it."""
	case = Case(program, directory / "launcher")
	text = fresh_file(case, kind)
	for key in ("mode_choice", "default_mode"):
		check(not re.search(rf"^#? ?{key} = ", text, re.M), f"launcher/{kind}: {key} in a new file")
	pack_menus = re.search(r"^#? ?pack_menus = ", text, re.M) is not None
	if kind == "server":
		check(not pack_menus, "launcher/server: pack_menus in a new file")
	else:
		check(pack_menus == (kind not in LAUNCHER_KINDS), f"launcher/{kind}: pack_menus in a new file: {pack_menus}")
	if "\n# mode = " not in text:
		check(kind in ("android", "xbox", "server"), f"launcher/{kind}: no launcher.mode")
		return
	check(launcher_of(case) == (1, "", 0), f"launcher/{kind}: a new file's {launcher_of(case)}")
	number = 0
	for mode, choice, default in itertools.product((None, '"ask"', '"cex"', '""'), (None, '"ask"', '"default"', '"Default"'),
		(None, '"cex"')):
		values = {name: value for name, value in zip(("launcher.mode", "launcher.mode_choice", "launcher.default_mode"),
			(mode, choice, default)) if value}
		label = f"launcher/{kind}/{values}"
		case = Case(program, directory / f"launcher_{number}")
		number += 1
		case.path.write_text(with_lines(text, values))
		before = case.text()
		mode_word, choice_word, default_word = (value.strip('"') if value else None for value in (mode, choice, default))

		def expected(mode_word, choice_word, default_word):
			chosen = bool(mode_word)
			# (an older file's word read as config_check_words has it, in any case)
			asks = mode_word.lower() == "ask" if chosen else (choice_word or "").lower() != "default"
			named = mode_word if chosen and not asks else default_word or ""
			return int(asks), named, int(chosen or choice_word is not None)

		want = expected(mode_word, choice_word, default_word)
		for _ in range(3):
			check(launcher_of(case) == want, f"{label}: {launcher_of(case)} not {want}")
			check(case.text() == before, f"{label}: written")
		# (the environment: launcher.mode's over the file's; the older two's
		# over launcher.mode, while its own isn't set)
		check(launcher_of(case, {"HALO_LAUNCHER_MODE": "cex"}) == (0, "cex", 1), f"{label}: HALO_LAUNCHER_MODE=cex")
		check(launcher_of(case, {"HALO_LAUNCHER_MODE": "ask"}) == (1, default_word or "", 1),
			f"{label}: HALO_LAUNCHER_MODE=ask")
		# (each older variable decides its own part: whether it asks, the
		# mode it names; the file's launcher.mode the rest)
		file_mode = mode_word if mode_word and mode_word.lower() != "ask" else None
		check(launcher_of(case, {"HALO_LAUNCHER_MODE_CHOICE": "default"}) == (0, file_mode or default_word or "", 1),
			f"{label}: HALO_LAUNCHER_MODE_CHOICE=default {launcher_of(case, {'HALO_LAUNCHER_MODE_CHOICE': 'default'})}")
		check(launcher_of(case, {"HALO_LAUNCHER_DEFAULT_MODE": "spv3"}) == (want[0], "spv3", want[2]),
			f"{label}: HALO_LAUNCHER_DEFAULT_MODE=spv3 {launcher_of(case, {'HALO_LAUNCHER_DEFAULT_MODE': 'spv3'})}")
		check(launcher_of(case, {"HALO_LAUNCHER_MODE_CHOICE": "default", "HALO_LAUNCHER_DEFAULT_MODE": "cex"}) ==
			(0, "cex", 1), f"{label}: both older variables")
		check(launcher_of(case, {"HALO_LAUNCHER_MODE_CHOICE": "default", "HALO_LAUNCHER_MODE": "ask"})[0] == 1,
			f"{label}: HALO_LAUNCHER_MODE over the older variables")
		check(case.text() == before, f"{label}: written by the environment")
		# (a choice: launcher.mode written, the older lines commented out
		# where they are; while it asks, an older default stays the one
		# shown first. Read the same at the next start)
		case.run("launcher", "ask")
		after = case.text()
		check(re.search(r'^mode = "ask"$', after, re.M) and not re.search(r"^mode_choice = ", after, re.M),
			f"{label}: ask chosen: {after}")
		check(launcher_of(case) == (1, default_word or "", 1), f"{label}: ask chosen {launcher_of(case)}")
		check((re.search(r"^default_mode = ", after, re.M) is not None) == (default is not None),
			f"{label}: ask chose the older default_mode")
		for start in range(2):
			if start:
				case.path.write_text(before)
			case.run("launcher", "cex")
			after = case.text()
			check(re.search(r'^mode = "cex"$', after, re.M) and not re.search(r"^(?:mode_choice|default_mode) = ", after, re.M),
				f"{label}: cex chosen: {after}")
			for key, value in (("mode_choice", choice), ("default_mode", default)):
				check((re.search(rf"^# {key} = ", after, re.M) is not None) == (value is not None or
					re.search(rf"^# {key} = ", before, re.M) is not None), f"{label}: {key}'s line after a choice")
			check(launcher_of(case) == (0, "cex", 1), f"{label}: cex chosen {launcher_of(case)}")
		# (a file a pick wrote, with an older variable: still answered, and
		# the pick's mode where the variable names none)
		check(launcher_of(case, {"HALO_LAUNCHER_DEFAULT_MODE": "cex"}) == (0, "cex", 1), f"{label}: picked, DEFAULT_MODE")
		check(launcher_of(case, {"HALO_LAUNCHER_MODE_CHOICE": "default"}) == (0, "cex", 1), f"{label}: picked, MODE_CHOICE")
		check(launcher_of(case, {"HALO_LAUNCHER_MODE_CHOICE": "ask"})[:1] == (1,) and
			launcher_of(case, {"HALO_LAUNCHER_MODE_CHOICE": "ask"})[2] == 1, f"{label}: picked, MODE_CHOICE=ask")
		case.run("launcher", "vanilla")
		case.run("launcher", "ask")
		check(launcher_of(case) == (1, "", 1) and re.search(r'^mode = "ask"$', case.text(), re.M),
			f"{label}: ask after a mode")


def audio_spatial_of(case, environment=None, *choice):
	_, output = case.run("spatial", *choice, environment_extra=environment)
	found = dict(re.findall(r"^audio_([a-z0-9]+)=(.*)$", output, re.M))
	return found["hrtf"], int(found["reverb"]), found["spatial"]


# audio.spatial's words: what each turns on (the HRTF's word, the reverb)
AUDIO_SPATIAL = {"off": ("off", 0), "reverb": ("off", 1), "headphones": ("on", 1), "auto": ("auto", 1), "hrtf": ("on", 0)}


def test_audio_spatial(program, directory, defaults, kind):
	"""3D AUDIO is one setting, audio.spatial: "headphones" (the HRTF and the
	reverb), "reverb", "auto", "off" or "hrtf" (the HRTF alone), its default
	what the two older ones' defaults were. While it isn't set, an older
	file's audio.hrtf and audio.reverb decide, as before (their variables over
	audio.spatial while HALO_AUDIO_SPATIAL isn't set), and nothing is written for any of
	them as the game starts. A pick writes audio.spatial and comments the older
	lines out where they are; a reset comments out all three. The older two
	are left out of a new file and never added to an older one."""
	case = Case(program, directory / "audio_spatial")
	text = fresh_file(case, kind)
	for key in ("hrtf", "reverb"):
		check(not re.search(rf"^#? ?{key} = ", text, re.M), f"audio_spatial/{kind}: {key} in a new file")
	if "\n# spatial = " not in text:
		check(kind in ("xbox", "server"), f"audio_spatial/{kind}: no audio.spatial")
		return
	console = kind in ("console", "x360", "wiiu")
	old_hrtf, old_reverb = ("off" if console else "on"), 1
	default = "reverb" if console else "headphones"
	check(re.search(rf'^# spatial = "{default}"$', text, re.M), f"audio_spatial/{kind}: the default line")
	check(audio_spatial_of(case) == (*AUDIO_SPATIAL[default], default), f"audio_spatial/{kind}: a new file's {audio_spatial_of(case)}")
	number = 0
	for three, hrtf, reverb in itertools.product((None, '"reverb"', '"Headphones"', '"hrtf"', '"bogus"'),
		(None, '"on"', '"off"', '"auto"', '"speakers"'), (None, "true", "false")):
		values = {name: value for name, value in zip(("audio.spatial", "audio.hrtf", "audio.reverb"), (three, hrtf, reverb))
			if value}
		label = f"audio_spatial/{kind}/{values}"
		case = Case(program, directory / f"audio_spatial_{number}")
		number += 1
		case.path.write_text(with_lines(text, values))
		before = case.text()

		def older():
			word = hrtf.strip('"') if hrtf else old_hrtf
			word = word if word in ("on", "auto") else "off"
			return word, int(reverb == "true") if reverb else old_reverb

		if three:
			word = three.strip('"').lower()
			want_hrtf, want_reverb = AUDIO_SPATIAL.get(word, AUDIO_SPATIAL[default])
		else:
			want_hrtf, want_reverb = older()
		shown = next((word for word, levels in AUDIO_SPATIAL.items() if levels == (want_hrtf, want_reverb)), "custom")
		want = (want_hrtf, want_reverb, shown)
		for _ in range(3):
			check(audio_spatial_of(case) == want, f"{label}: {audio_spatial_of(case)} not {want}")
			check(case.text() == before, f"{label}: written")
		# (the environment: audio.spatial's over the file's; the older two's over
		# audio.spatial, while its own isn't set)
		check(audio_spatial_of(case, {"HALO_AUDIO_SPATIAL": "off"}) == ("off", 0, "off"), f"{label}: HALO_AUDIO_SPATIAL=off")
		check(audio_spatial_of(case, {"HALO_REVERB": "false"})[1] == 0, f"{label}: HALO_REVERB=false")
		check(audio_spatial_of(case, {"HALO_AUDIO_HRTF": "off"})[0] == "off", f"{label}: HALO_AUDIO_HRTF=off")
		check(audio_spatial_of(case, {"HALO_AUDIO_HRTF": "off", "HALO_AUDIO_SPATIAL": "auto"}) == ("auto", 1, "auto"),
			f"{label}: HALO_AUDIO_SPATIAL over the older variables")
		check(case.text() == before, f"{label}: written by the environment")
		# (a pick: audio.spatial written, the older lines commented out where they
		# are, nothing added; read the same at the next start)
		case.run("spatial", "reverb")
		after = case.text()
		check(re.search(r'^spatial = "reverb"$', after, re.M) and not re.search(r"^(?:hrtf|reverb) = ", after, re.M),
			f"{label}: reverb picked: {after}")
		for key, value in (("hrtf", hrtf), ("reverb", reverb)):
			check((re.search(rf"^# {key} = ", after, re.M) is not None) == (value is not None),
				f"{label}: {key}'s line after a pick")
		check(audio_spatial_of(case) == ("off", 1, "reverb"), f"{label}: reverb picked {audio_spatial_of(case)}")
		case.run("spatial", "reset")
		check(audio_spatial_of(case) == (*AUDIO_SPATIAL[default], default) and
			not re.search(r"^(?:spatial|hrtf|reverb) = ", case.text(), re.M), f"{label}: reset")


def test_rows_downloads(program, directory, kind):
	"""MAP DOWNLOADS (ASK, ALWAYS, NEVER) is the one row for missing maps and
	playlists' maps, and a pick writes network.map_downloads alone; FROM
	OTHER PLAYERS (network.map_downloads_from_host) stays its own row, ASK by
	default (asked once, the first time); network.playlist_downloads has none."""
	case = Case(program, directory / "rows_downloads")
	text = fresh_file(case, kind)
	_, output = case.run("rows", "value", "network.map_downloads", "network.map_downloads_from_host",
		"network.playlist_downloads")
	rows = row_values(output)
	check(rows["network.playlist_downloads"] is None, f"rows/downloads: playlist row {rows}")
	if "\n# map_downloads = " not in text:
		return
	check(rows["network.map_downloads"] == ("ASK", 0, 0, 3), f"rows/downloads: {rows}")
	if rows["network.map_downloads_from_host"]:
		check(rows["network.map_downloads_from_host"] == ("ASK", 1, 1, 3), f"rows/downloads: from host {rows}")
	# (a step: the older line commented out where it is, the choice decides)
	older = with_lines(text, {"network.playlist_downloads": '"never"'})
	case.path.write_text(older)
	_, output = case.run("rows", "change", "network.map_downloads", "1")
	check(row_values(output)["network.map_downloads"][:2] == ("ALWAYS", 1) and '\nmap_downloads = "always"' in case.text()
		and '\n# playlist_downloads = "ask"' in case.text() and playlist_of(case) == "always", f"rows/downloads: {output}")
	# (DEFAULTS: both back to following the default)
	case.path.write_text(with_lines(older, {"network.map_downloads": '"always"'}))
	check(playlist_of(case) == "never", "rows/downloads: both set, the stricter")
	_, output = case.run("rows", "page", "network.map_downloads:0:1", "value", "network.map_downloads")
	check("network.map_downloads.accept=2" in output and playlist_of(case) == "ask" and
		not re.search(r"^(?:map|playlist)_downloads = ", case.text(), re.M), f"rows/downloads: defaults {output}")


def interpolation_of(case, environment=None):
	_, output = case.run("frame", environment_extra=environment)
	return int(re.search(r"^interpolation=(\d)$", output, re.M).group(1))


def test_frame_rate(program, directory, defaults, kind):
	"""Smooth motion follows display.max_fps: 30 draws the game's own frames,
	any other smooth. While display.max_fps isn't set, an older file's
	display.interpolation decides, as before, and nothing is written for
	either; HALO_INTERPOLATION decides over both. display.interpolation is
	left out of a new file and never added to an older one."""
	case = Case(program, directory / "frame")
	text = fresh_file(case, kind)
	# (the dedicated server reads display.interpolation itself,
	# server_platform.c, and asks nothing: no FRAME RATE there)
	if "\n# max_fps = " not in text or kind == "server":
		check(not re.search(r"^#? ?interpolation = ", text, re.M), f"frame/{kind}: interpolation in the file")
		return
	check(not re.search(r"^#? ?interpolation = ", text, re.M), "frame: interpolation in a new file")
	check(interpolation_of(case) == 1, "frame: a new file's not smooth")
	number = 0
	for max_fps, interpolation in itertools.product((None, "30", "0", "60", "-1"), (None, "true", "false")):
		values = {name: value for name, value in zip(("display.max_fps", "display.interpolation"),
			(max_fps, interpolation)) if value}
		label = f"frame/{values}"
		case = Case(program, directory / f"frame_{number}")
		number += 1
		case.path.write_text(with_lines(text, values))
		before = case.text()
		# (a rate other than 30 beside interpolation false: the game's own
		# frames, as before, until the new defaults' question is answered)
		asked = max_fps not in (None, "30") and interpolation == "false"
		want = 0 if asked else int(max_fps != "30") if max_fps else int(interpolation != "false")
		for _ in range(3):
			check(interpolation_of(case) == want, f"{label}: {interpolation_of(case)} not {want}")
			check(case.text() == before, f"{label}: written")
			count, words = pending(case)
			check(("Smooth motion at your frame rate" in words) == asked, f"{label}: asked {words}")
		# (the environment: HALO_INTERPOLATION over both, HALO_MAX_FPS over the file's)
		for value in ("true", "false"):
			check(interpolation_of(case, {"HALO_INTERPOLATION": value}) == int(value == "true"),
				f"{label}: HALO_INTERPOLATION={value}")
			check(interpolation_of(case, {"HALO_INTERPOLATION": value, "HALO_MAX_FPS": "60"}) == int(value == "true"),
				f"{label}: HALO_INTERPOLATION={value} HALO_MAX_FPS=60")
		check(interpolation_of(case, {"HALO_MAX_FPS": "30"}) == 0, f"{label}: HALO_MAX_FPS=30")
		if asked:
			# (the answer: Keep mine writes FRAME RATE 30, the new settings
			# nothing; asked once)
			for answer in ("keep", "new"):
				case.path.write_text(before)
				case.run("answer", answer)
				text_after = case.text()
				check(re.search(rf"^defaults_answered = {GENERATION}$", text_after, re.M), f"{label}: {answer} not written")
				check(("\nmax_fps = 30" in text_after) == (answer == "keep") and "\ninterpolation = false" in text_after,
					f"{label}: {answer} wrote {re.findall(r'^(?:max_fps|interpolation) = .*$', text_after, re.M)}")
				check(interpolation_of(case) == int(answer == "new") and pending(case)[0] == 0, f"{label}: {answer}")
			case.path.write_text(before)
		check(interpolation_of(case, {"HALO_MAX_FPS": "144"}) == 1, f"{label}: HALO_MAX_FPS=144")
		check(case.text() == before, f"{label}: written by the environment")
		# (changed after the first start: display.interpolation edited goes on
		# counting while display.max_fps isn't set; FRAME RATE written decides,
		# and reset goes back to the older one)
		# (an older line edited in beside a rate is asked about too, and draws
		# as before until then; FRAME RATE picked comments the older line out
		# where it is, so the pick decides from then on, and its reset is the
		# default's smooth motion)
		case.path.write_text(with_lines(case.text(), {"display.interpolation": "false"}))
		check(interpolation_of(case) == 0, f"{label}: edited")
		for value in ("30", "120"):
			case.run("frame", value)
			check(interpolation_of(case) == int(value != "30") and pending(case)[0] == 0, f"{label}: picked {value}")
			check(not re.search(r"^interpolation = ", case.text(), re.M) and
				re.search(r"^# interpolation = true$", case.text(), re.M), f"{label}: older line after a pick")
		case.path.write_text(with_lines(case.text(), {"display.interpolation": "false"}))
		case.run("frame", "reset")
		check(interpolation_of(case) == 1 and not re.search(r"^(?:max_fps|interpolation) = ", case.text(), re.M),
			f"{label}: reset")


def test_steamdeck_rows(program, directory, kind):
	"""The Steam Deck build's own rows (configure.py --steam-deck): FRAME
	RATE has the Deck's slider rates (30 (XBOX), 40, 45, 60, 90 (OLED),
	DISPLAY) with DISPLAY its default; MENU FRAME RATE (tuning.menu_fps) is
	30 and FRAME WAIT (tuning.frame_wait) SLEEP; a pick of 40 writes
	display.max_fps 40, and OFF tuning.menu_fps 0."""
	case = Case(program, directory / "steamdeck_rows")
	fresh_file(case, "desktop")
	_, output = case.run("rows", "value", "display.max_fps", "tuning.menu_fps", "tuning.frame_wait")
	rows = row_values(output)
	check(rows["display.max_fps"] == ("DISPLAY", 5, 5, 6), f"steamdeck/frame: {rows}")
	check(rows["tuning.menu_fps"] == ("30", 1, 1, 4), f"steamdeck/menus: {rows}")
	check(rows["tuning.frame_wait"] and rows["tuning.frame_wait"][0] == "SLEEP", f"steamdeck/wait: {rows}")
	_, output = case.run("rows", "choose", "display.max_fps", "1", "choose", "tuning.menu_fps", "0")
	check("\nmax_fps = 40" in case.text() and "\nmenu_fps = 0" in case.text(), f"steamdeck/picks: {output}")


def test_steamdeck_lcd_rows(program, directory, kind):
	"""The LCD Deck (board "Jupiter", HALO_STEAM_DECK_BOARD) is 60 Hz and
	SDR: FRAME RATE has no 90 there and HDR no HDR DISPLAY, and a file's 90
	and HDR DISPLAY (an OLED Deck's) run as 60 and TONE MAPPED, quietly and
	for the run alone: config.toml keeps them. The OLED Deck ("Galileo") and
	a machine that isn't a Deck keep every choice and the file's values."""
	def lists(case, board):
		_, output = case.run("rows", "valuelists", environment_extra={"HALO_STEAM_DECK_BOARD": board})
		return dict(re.findall(r"^(display\.max_fps|display\.hdr)\.rowvalues=(.*)$", output, re.M))

	def shown(case, board):
		extra = {"HALO_STEAM_DECK_BOARD": board}
		values, _ = case.run("get", "display.max_fps", "display.hdr", "display.hdr_output", environment_extra=extra)
		_, output = case.run("rows", "value", "display.max_fps", "display.hdr", environment_extra=extra)
		return values, row_values(output)

	every_rate, every_hdr = "30|40|45|60|90|0", "off|tone_mapped|hdr_display"
	case = Case(program, directory / "steamdeck_lcd_fresh")
	fresh_file(case, "desktop")
	for board, rates, hdr in (("Jupiter", "30|40|45|60|0", "off|tone_mapped"), ("Galileo", every_rate, every_hdr),
			("", every_rate, every_hdr)):
		label = f"steamdeck/{board or 'no deck'}"
		check(lists(case, board) == {"display.max_fps": rates, "display.hdr": hdr},
			f"{label}: {lists(case, board)}")
		_, rows = shown(case, board)
		count = rates.count("|") + 1
		check(rows["display.max_fps"] == ("DISPLAY", count - 1, count - 1, count), f"{label}/fresh: {rows}")
	# (an OLED Deck's file)
	case = Case(program, directory / "steamdeck_lcd_oled_file")
	fresh_file(case, "desktop")
	case.path.write_text(with_lines(case.text(),
		{"display.max_fps": "90", "display.hdr": "true", "display.hdr_output": "true"}))
	before = case.text()
	values, rows = shown(case, "Jupiter")
	check((values["display.max_fps"], values["display.hdr_output"]) == ("60", "false"), f"steamdeck/lcd file: {values}")
	check(rows["display.max_fps"][:2] == ("60", 3) and rows["display.hdr"][:2] == ("TONE MAPPED", 1),
		f"steamdeck/lcd file rows: {rows}")
	check(case.text() == before, "steamdeck/lcd file: config.toml written")
	for board in ("Galileo", ""):
		values, rows = shown(case, board)
		check((values["display.max_fps"], values["display.hdr_output"]) == ("90", "true"),
			f"steamdeck/{board or 'no deck'} file: {values}")
		check(rows["display.max_fps"][:2] == ("90 (OLED)", 4) and rows["display.hdr"][:2] == ("HDR DISPLAY", 2),
			f"steamdeck/{board or 'no deck'} file rows: {rows}")
	# (a pick on the LCD Deck is written as on any other)
	_, output = case.run("rows", "choose", "display.max_fps", "1", environment_extra={"HALO_STEAM_DECK_BOARD": "Jupiter"})
	check(re.search(r"^max_fps = 40$", case.text(), re.M), f"steamdeck/lcd pick: {output}")


def test_rows_frame_rate(program, directory, kind):
	"""FRAME RATE (30 (XBOX), 60, 120, 144, DISPLAY, UNLIMITED; Android's
	with 40, 45 and 90 too, #4694) shows 30 for an older file's
	display.interpolation off while display.max_fps isn't set; a pick writes
	display.max_fps alone, and smooth motion follows it. Its DEFAULTS give
	DISPLAY, written where the older setting would show 30 without it.
	SMOOTH MOTION has no row."""
	case = Case(program, directory / "rows_frame")
	text = fresh_file(case, kind)
	_, output = case.run("rows", "value", "display.max_fps", "display.interpolation")
	rows = row_values(output)
	check(rows["display.interpolation"] is None, f"rows/frame: SMOOTH MOTION {rows}")
	if "\n# max_fps = " not in text:
		return
	# (a console's: 30 (XBOX) and DISPLAY, as its page of widgets has them)
	if kind == "console":
		check(rows["display.max_fps"] == ("DISPLAY", 1, 1, 2), f"rows/frame: {rows}")
		return
	# (where DISPLAY is, of how many, and the one a step from 30 gives)
	display, count, step = (7, 9, "40") if kind == "android" else (4, 6, "60")
	check(rows["display.max_fps"] == ("DISPLAY", display, display, count), f"rows/frame: {rows}")
	# (30 picked: display.max_fps 30 alone, the game's own frames)
	_, output = case.run("rows", "choose", "display.max_fps", "0")
	check(row_values(output)["display.max_fps"][:2] == ("30 (XBOX)", 0) and "\nmax_fps = 30" in case.text() and
		not re.search(r"^#? ?interpolation = ", case.text(), re.M) and interpolation_of(case) == 0,
		f"rows/frame: 30 {output}")
	# (an older file's display.interpolation off: 30, and a step writes display.max_fps)
	older = with_lines(text, {"display.interpolation": "false"})
	case.path.write_text(older)
	_, output = case.run("rows", "value", "display.max_fps")
	check(row_values(output)["display.max_fps"] == ("30 (XBOX)", 0, display, count), f"rows/frame: older {output}")
	_, output = case.run("rows", "change", "display.max_fps", "1")
	check(row_values(output)["display.max_fps"][:2] == (step, 1) and f"\nmax_fps = {step}" in case.text() and
		"\n# interpolation = true" in case.text() and interpolation_of(case) == 1 and pending(case)[0] == 0,
		f"rows/frame: older step {output}")
	# (DEFAULTS, or DISPLAY picked, over the older file: DISPLAY, the older
	# line commented out where it is)
	for defaulted, accepted in (("1", "2"), ("0", "2")):
		case.path.write_text(older)
		_, output = case.run("rows", "page", f"display.max_fps:{display}:{defaulted}", "value", "display.max_fps")
		check(f"display.max_fps.accept={accepted}" in output and row_values(output)["display.max_fps"][:2] == ("DISPLAY", display)
			and not re.search(r"^(?:max_fps|interpolation) = ", case.text(), re.M) and interpolation_of(case) == 1,
			f"rows/frame: defaults {defaulted} {output}")
	# (DEFAULTS over a new file's 30: reset, as other rows are)
	case.path.write_text(with_lines(text, {"display.max_fps": "30"}))
	_, output = case.run("rows", "page", f"display.max_fps:{display}:1", "value", "display.max_fps")
	check("display.max_fps.accept=2" in output and not re.search(r"^max_fps = ", case.text(), re.M) and
		interpolation_of(case) == 1, f"rows/frame: defaults {output}")
	# (a number the row doesn't list, from an older version: shown as it is)
	case.path.write_text(with_lines(text, {"display.max_fps": "165"}))
	_, output = case.run("rows", "value", "display.max_fps")
	check(row_values(output)["display.max_fps"][:2] == ("165", -1), f"rows/frame: 165 {output}")


def vsync_lines(text):
	return re.findall(r"^(?:vsync|present_mode) = .*$", text, re.M)


def test_vsync_row(program, directory, defaults, kind):
	"""The V-SYNC row reads display.vsync and tuning.present_mode as one:
	OFF, ON, and ADAPTIVE where the build has tuning.present_mode. Nothing is
	written for it as the game starts; a level picked writes display.vsync,
	and tuning.present_mode only where it changes (OFF keeps it)."""
	case = Case(program, directory / "vsync")
	text = fresh_file(case, kind)
	_, output = case.run("vsync")
	if "\n# vsync = " not in text:
		check(kind in ("server", "xbox") or "vsync_shown=(none)" in output, f"vsync/{kind}: {output}")
		return
	present = "\n# present_mode = " in text
	check("vsync_shown=on" in output, f"vsync: new file {output}")
	number = 0
	for vsync, mode in itertools.product((None, "true", "false"), (None, '"vblank"', '"adaptive"')):
		values = {name: value for name, value in zip(("display.vsync", "tuning.present_mode"), (vsync, mode)) if value}
		if "tuning.present_mode" in values and not present:
			continue
		case = Case(program, directory / f"vsync_{number}")
		number += 1
		case.path.write_text(with_lines(text, values))
		before = case.text()
		want = "off" if vsync == "false" else "adaptive" if mode == '"adaptive"' else "on"
		for _ in range(3):
			_, output = case.run("vsync")
			check(f"vsync_shown={want}" in output and case.text() == before, f"vsync/{values}: {output}")
		_, output = case.run("vsync", environment_extra={"HALO_NO_VSYNC": "1"})
		check("vsync_shown=off" in output, f"vsync/{values}: HALO_NO_VSYNC {output}")
		if present:
			_, output = case.run("vsync", environment_extra={"HALO_PRESENT_MODE": "adaptive"})
			check(f"vsync_shown={'off' if vsync == 'false' else 'adaptive'}" in output, f"vsync/{values}: HALO_PRESENT_MODE")
		for level in ("off", "on", "adaptive"):
			case.path.write_text(before)
			_, output = case.run("vsync", level)
			if level == "adaptive" and not present:
				check("choose failed" in output and case.text() == before, f"vsync/{values}: adaptive {output}")
				continue
			check(f"vsync_shown={level}" in output, f"vsync/{values}: {level} {output}")
			lines = vsync_lines(case.text())
			want_lines = ["vsync = false" if level == "off" else "vsync = true"]
			old_mode = mode.strip('"') if mode else "vblank"
			if level != "off" and present and (old_mode == "adaptive") != (level == "adaptive"):
				want_lines.append(f'present_mode = "{"adaptive" if level == "adaptive" else "vblank"}"')
			elif mode:
				want_lines.append(f"present_mode = {mode}")
			check(sorted(lines) == sorted(want_lines), f"vsync/{values}: {level} wrote {lines} not {want_lines}")


def test_rows_vsync(program, directory, kind):
	"""V-SYNC on the setup screen and the new Video Setup: OFF, ON and,
	where the build has tuning.present_mode, ADAPTIVE. ON picked by a step
	writes as the setup screen's step does; DEFAULTS put both settings back;
	and it doesn't touch PRESET (no preset sets tuning.present_mode here)."""
	case = Case(program, directory / "rows_vsync")
	text = fresh_file(case, kind)
	_, output = case.run("rows", "value", "display.vsync")
	row = row_values(output)["display.vsync"]
	present = "\n# present_mode = " in text
	check(row == ("ON", 1, 1, 3 if present else 2), f"rows/vsync/{kind}: {row}")
	if not present:
		return
	adaptive = with_lines(text, {"tuning.present_mode": '"adaptive"'})
	case.path.write_text(adaptive)
	_, output = case.run("rows", "value", "display.vsync")
	check(row_values(output)["display.vsync"][:2] == ("ADAPTIVE", 2), f"rows/vsync: adaptive {output}")
	# (a step from ADAPTIVE wraps to OFF, which keeps present_mode; then ON)
	_, output = case.run("rows", "change", "display.vsync", "1")
	check(row_values(output)["display.vsync"][:2] == ("OFF", 0) and
		sorted(vsync_lines(case.text())) == ['present_mode = "adaptive"', "vsync = false"], f"rows/vsync: off {output}")
	_, output = case.run("rows", "change", "display.vsync", "1")
	check(row_values(output)["display.vsync"][:2] == ("ON", 1) and
		sorted(vsync_lines(case.text())) == ['present_mode = "vblank"', "vsync = true"], f"rows/vsync: on {output}")
	# (the page: ON picked by a step is written; DEFAULTS reset both)
	for defaulted, accepted, lines in (("0", "1", ['present_mode = "vblank"', "vsync = true"]), ("1", "2", [])):
		case.path.write_text(adaptive)
		_, output = case.run("rows", "page", f"display.vsync:1:{defaulted}", "value", "display.vsync")
		check(f"display.vsync.accept={accepted}" in output and row_values(output)["display.vsync"][:2] == ("ON", 1) and
			sorted(vsync_lines(case.text())) == lines, f"rows/vsync: page {defaulted} {output} {vsync_lines(case.text())}")
	# (PRESET and V-SYNC on one page: PRESET first, then ADAPTIVE kept, and
	# PRESET not CUSTOM for it)
	case.path.write_text(text)
	_, output = case.run("rows", "value", "display.preset")
	if row_values(output).get("display.preset"):
		_, output = case.run("rows", "page", "display.preset:2:0", "display.vsync:2:0", "value", "display.preset",
			"display.vsync")
		rows = row_values(output)
		check(rows["display.vsync"][0] == "ADAPTIVE" and rows["display.preset"][0] == "PERFORMANCE",
			f"rows/vsync: with PRESET {output}")


WINDOW_OLD = ("display.fullscreen", "display.window_scale")


def window_of(case, environment=None):
	_, output = case.run("window", environment_extra=environment)
	return re.search(r"^display_mode=(.*)$", output, re.M).group(1), re.search(r"^window_size=(.*)$", output, re.M).group(1)


def test_window_keys(program, directory, defaults, kind):
	"""display.mode and display.window_size, the window's: while one is
	empty (or not one of its values), an older file's or the environment's
	display.fullscreen (true: borderless) or display.window_scale (times
	640x480) gives it, and nothing is written for it; one set always wins.
	The older two are left out of a new file and never added to an older
	one."""
	case = Case(program, directory / "window")
	text = fresh_file(case, kind)
	if "\n# mode = " not in text:
		check("fullscreen = " not in text and "window_scale = " not in text, f"window/{kind}: older keys")
		return
	check("fullscreen = " not in text and "window_scale = " not in text, "window: older keys in a new file")
	default_mode, default_size = window_of(case)
	check(default_size == "1280x960" and default_mode in ("borderless", "windowed"), f"window: {default_mode} {default_size}")
	modes = (None, '""', '"fullscreen"', '"Windowed"', '"bogus"')
	number = 0
	for mode, fullscreen in itertools.product(modes, (None, "true", "false")):
		for size, scale in ((None, None), (None, "3"), ('""', "1"), ('"1600x900"', "3"), ('"100x100"', "3"), ('"1600x900"', None)):
			values = {name: value for name, value in zip(("display.mode", "display.fullscreen", "display.window_size",
				"display.window_scale"), (mode, fullscreen, size, scale)) if value}
			label = f"window/{values}"
			case = Case(program, directory / f"window_{number}")
			number += 1
			case.path.write_text(with_lines(text, values))
			before = case.text()
			word = (mode or "").strip('"').lower()
			want_mode = word if word in ("fullscreen", "borderless", "windowed") else \
				("borderless" if fullscreen == "true" else "windowed") if fullscreen else default_mode
			want_size = "1600x900" if size == '"1600x900"' else f"{640 * int(scale or 2)}x{480 * int(scale or 2)}"
			for _ in range(3):
				check(window_of(case) == (want_mode, want_size), f"{label}: {window_of(case)} not {(want_mode, want_size)}")
				check(case.text() == before, f"{label}: written")
			# (the environment over the file: an older variable only while
			# the new setting is empty)
			for variable, value, wanted in (("HALO_FULLSCREEN", "false", "windowed"), ("HALO_FULLSCREEN", "true", "borderless"),
				("HALO_DISPLAY_MODE", "fullscreen", "fullscreen")):
				got = window_of(case, {variable: value})[0]
				expected = wanted if variable == "HALO_DISPLAY_MODE" or want_mode != word else want_mode
				check(got == expected, f"{label}: {variable}={value} {got} not {expected}")
			got = window_of(case, {"HALO_WINDOW_SCALE": "1"})[1]
			check(got == (want_size if size == '"1600x900"' else "640x480"), f"{label}: HALO_WINDOW_SCALE {got}")
		# (changed after the first start: an older one edited goes on
		# counting while the new one is empty)
		case.path.write_text(with_lines(case.text(), {"display.fullscreen": "false" if want_mode == "borderless" else "true",
			"display.window_scale": "1"}))
		flipped = {"borderless": "windowed", "windowed": "borderless"}.get(want_mode, want_mode)
		got = window_of(case)[0]
		check(got == (flipped if word not in ("fullscreen", "borderless", "windowed") else want_mode), f"{label}: edited {got}")


def test_rows_window(program, directory, kind):
	"""DISPLAY MODE and WINDOW SIZE show what an older file's
	display.fullscreen and display.window_scale give while display.mode and
	display.window_size are empty, and a pick writes the new setting only."""
	case = Case(program, directory / "rows_window")
	text = fresh_file(case, kind)
	if "\n# mode = " not in text:
		return
	case.path.write_text(with_lines(text, {"display.fullscreen": "false", "display.window_scale": "1"}))
	_, output = case.run("rows", "value", "display.mode")
	rows = row_values(output)
	check(rows["display.mode"][0] == "WINDOWED", f"rows/window: {rows}")
	_, output = case.run("rows", "value", "display.window_size")
	check(row_values(output)["display.window_size"] is None or row_values(output)["display.window_size"][0] == "640x480",
		f"rows/window: {output}")
	# (a step from what it shows: WINDOWED's neighbors)
	_, output = case.run("rows", "change", "display.mode", "-1")
	shown = row_values(output)["display.mode"][0]
	check(shown == "BORDERLESS" and '\nmode = "borderless"' in case.text() and "\nfullscreen = false" in case.text(),
		f"rows/window: change {shown}")
	case.path.write_text(with_lines(text, {"display.fullscreen": "true", "display.window_scale": "3"}))
	_, output = case.run("rows", "value", "display.mode")
	check(row_values(output)["display.mode"][0] == "BORDERLESS", f"rows/window: {output}")
	# (the default, as DEFAULTS sets it: what the older keys give, whatever
	# display.mode and display.window_size are, as the setup screen's reset)
	for fullscreen, scale, mode_name, size in (("true", "2", "BORDERLESS", "1280x960"), ("false", "1", "WINDOWED", "640x480"),
		(None, None, None, "1280x960")):
		values = {"display.mode": '"windowed"', "display.window_size": '"1600x900"'}
		values.update({name: value for name, value in (("display.fullscreen", fullscreen), ("display.window_scale", scale)) if value})
		case.path.write_text(with_lines(text, values))
		_, output = case.run("rows", "value", "display.mode")
		mode = row_values(output)["display.mode"]
		_, output = case.run("rows", "value", "display.window_size")
		window = row_values(output)["display.window_size"]
		case.path.write_text(with_lines(text, values))
		# (the default's index names what the reset gives)
		_, output = case.run("rows", "reset", "display.mode")
		reset_mode = row_values(output)["display.mode"]
		check(mode[2] == reset_mode[1] and (mode_name is None or reset_mode[0] == mode_name),
			f"rows/window/default {values}: {mode} reset {reset_mode}")
		if window:
			case.path.write_text(with_lines(text, values))
			_, output = case.run("rows", "reset", "display.window_size")
			reset_window = row_values(output)["display.window_size"]
			check(window[2] == reset_window[1] >= 0 and reset_window[0].lower() == size,
				f"rows/window/default size {values}: {window} reset {reset_window}")


HDR_DETAILS = {"display.hdr_tone_mapping": 1, "display.hdr_exposure": 1, "display.hdr_paper_white": 2,
	"display.hdr_peak": 2, "display.hdr_ui_nits": 2}


def test_rows_hdr(program, directory, kind):
	"""The HDR row (settings_rows.c) as the setup screen and the Chupathingy
	menus show it: OFF, TONE MAPPED or HDR DISPLAY from display.hdr and
	display.hdr_output, its other rows only with HDR on (an HDR display's
	only with HDR DISPLAY). A step writes display.hdr, and
	display.hdr_output only where the level needs it changed; a restart
	only for a change of HDR DISPLAY; a reset sets both back to following
	their defaults. Android has no row."""
	names = ("OFF", "TONE MAPPED", "HDR DISPLAY")

	def case_with(name, values):
		case = Case(program, directory / f"rows_hdr_{name}")
		if values:
			set_look_file(case, kind, values)
		else:
			fresh_file(case, kind)
		return case

	def shown(case, *commands):
		_, output = case.run("rows", *commands, "value", "display.hdr", *HDR_DETAILS)
		return row_values(output), output

	rows, output = shown(case_with("fresh", None))
	if "\n# hdr = " not in case_with("probe", None).text():
		check(rows["display.hdr"] is None, f"rows/hdr/{kind}: {output}")
		return
	for number, (hdr, output_value) in enumerate(itertools.product((None, "false", "true"), repeat=2)):
		values = {name: value for name, value in zip(HDR_KEYS, (hdr, output_value)) if value}
		level = 0 if hdr != "true" else 2 if output_value == "true" else 1
		label = f"rows/hdr/{hdr}/{output_value}"
		case = case_with(str(number), values)
		before = case.text()
		rows, output = shown(case)
		check(rows["display.hdr"] == (names[level], level, 0, 3), f"{label}: {rows['display.hdr']}")
		for key, needs in HDR_DETAILS.items():
			check((rows[key] is not None) == (level >= needs), f"{label}: {key} {rows[key]}")
		check(case.text() == before, f"{label}: written")
		# (each level chosen, as a page's accept: what is written)
		for choice in range(3):
			case = case_with(f"{number}_{choice}", values)
			_, output = case.run("rows", "choose", "display.hdr", str(choice), "restart", "display.hdr")
			rows = row_values(output)
			check(rows["display.hdr"][:2] == (names[choice], choice), f"{label}/choose {choice}: {output}")
			check(("choose=1" in output) == (choice != level), f"{label}/choose {choice}: {output}")
			restart = (choice == 2) != (level == 2)
			check(f"display.hdr.restart={int(restart)}" in output, f"{label}/choose {choice}: restart {output}")
			lines = hdr_lines(case.text())
			if choice == level:
				check(case.text() == before, f"{label}/choose {choice}: written {lines}")
				continue
			want = ["hdr = true" if choice else "hdr = false"]
			if choice == 2 or (choice == 1 and output_value == "true"):
				want.append("hdr_output = " + ("true" if choice == 2 else "false"))
			elif output_value:
				want.append(f"hdr_output = {output_value}")
			check(sorted(lines) == sorted(want), f"{label}/choose {choice}: {lines} not {want}")
	# (the setup screen's steps, and its reset)
	case = case_with("steps", None)
	_, output = case.run("rows", "change", "display.hdr", "1", "restart", "display.hdr")
	check(row_values(output)["display.hdr"][0] == "TONE MAPPED" and "display.hdr.restart=0" in output and
		hdr_lines(case.text()) == ["hdr = true"], f"rows/hdr/step: {output} {hdr_lines(case.text())}")
	_, output = case.run("rows", "change", "display.hdr", "1", "restart", "display.hdr")
	check(row_values(output)["display.hdr"][0] == "HDR DISPLAY" and "display.hdr.restart=1" in output and
		sorted(hdr_lines(case.text())) == ["hdr = true", "hdr_output = true"], f"rows/hdr/step: {output}")
	_, output = case.run("rows", "change", "display.hdr", "1")
	check(row_values(output)["display.hdr"][0] == "OFF" and
		sorted(hdr_lines(case.text())) == ["hdr = false", "hdr_output = true"], f"rows/hdr/step: {output}")
	# (the new Video Setup's accept: OFF picked writes what the step writes,
	# display.hdr_output kept; OFF from DEFAULTS is the reset, both back)
	for defaulted, want in (("0", ["hdr = false", "hdr_output = true"]), ("1", [])):
		page = case_with(f"page_{defaulted}", {"display.hdr": "true", "display.hdr_output": "true"})
		_, output = page.run("rows", "page", f"display.hdr:0:{defaulted}")
		check(sorted(hdr_lines(page.text())) == want, f"rows/hdr/page {defaulted}: {hdr_lines(page.text())} {output}")
	_, output = case.run("rows", "change", "display.hdr", "-1", "reset", "display.hdr")
	check(row_values(output)["display.hdr"][0] == "OFF" and not hdr_lines(case.text()),
		f"rows/hdr/reset: {output} {hdr_lines(case.text())}")


def test_rows_page_defaults(program, directory, kind):
	"""The new Video Setup's DEFAULTS (Y) then accept: PRESET and LIGHTING go
	back to following their defaults (nothing written for them, nothing the
	preset sets changed), while a level picked by hand is still written; and
	a page is written PRESET first, then LIGHTING, then the rest, so a
	setting the preset sets keeps the value picked with it."""
	presets = {"desktop": "performance", "desktop_glow": "performance", "desktop32": "performance",
		"steamlink": None, "console": "xbox", "android": "performance"}
	keys = ("display.light_effects", "display.doors_block_light", "display.per_pixel_lighting",
		"display.shadow_resolution", "display.anti_aliasing")
	case = Case(program, directory / "page_defaults")
	if presets[kind]:
		set_look_file(case, kind, {"display.preset": f'"{presets[kind]}"'})
	else:
		fresh_file(case, kind)
	text = case.text()
	for rows_key in ("display.lighting", "display.preset"):
		case.path.write_text(text)
		before, _ = case.get(*keys)
		_, output = case.run("rows", "value", rows_key)
		default = row_values(output)[rows_key][2]
		_, output = case.run("rows", "page", f"{rows_key}:{default}:1")
		check(f"{rows_key}.accept=2" in output, f"page/{kind}/{rows_key}: {output}")
		key = rows_key.split(".", 1)[1]
		check(not re.search(rf"^{key} = ", case.text(), re.M), f"page/{kind}/{rows_key}: written")
		if rows_key == "display.lighting":
			values, _ = case.get(*keys)
			check(values == before, f"page/{kind}/{rows_key}: {before} -> {values}")
	# (the default level picked by hand, by a step: written)
	case.path.write_text(text)
	_, output = case.run("rows", "value", "display.lighting")
	default = row_values(output)["display.lighting"][2]
	_, output = case.run("rows", "page", f"display.lighting:{default}:0")
	check("display.lighting.accept=1" in output and re.search(r'^lighting = "enhanced"$', case.text(), re.M),
		f"page/{kind}/picked: {output}")
	# (ANTI-ALIASING picked before PRESET on the page: it keeps the pick)
	case = Case(program, directory / "page_order")
	fresh_file(case, kind)
	_, output = case.run("rows", "value", "display.anti_aliasing", "display.preset")
	rows = row_values(output)
	if not rows.get("display.anti_aliasing") or not rows.get("display.preset"):
		return
	aa = rows["display.anti_aliasing"]
	pick = (aa[1] + 1) % aa[3]
	case.run("rows", "page", f"display.anti_aliasing:{pick}:0", "display.preset:2:0")
	_, output = case.run("rows", "value", "display.anti_aliasing", "display.preset")
	check(row_values(output)["display.anti_aliasing"][1] == pick and
		re.search(r'^preset = "performance"$', case.text(), re.M), f"page/{kind}/order: {output}")


def test_lighting(program, directory, defaults, kind):
	"""display.lighting: "enhanced" by default, the settings' own defaults;
	"xbox" turns the light effects off and lets light through doors; "max"
	turns per-pixel lighting on (and the glow where there is one). A level
	chosen sets its settings again; one set by hand after shows CUSTOM. The
	Xbox preset gives "xbox"; Performance keeps "enhanced" with its own light
	effects off, unless a level is chosen. A file from before the setting
	with its lighting set by hand shows the level that makes, and nothing is
	written; and the dedicated server has none."""
	case = Case(program, directory / "lighting")
	values, output = case.get("display.lighting", "display.doors_block_light", "display.per_pixel_lighting")
	lines = lighting_lines(output)
	if kind == "server":
		check(not lines and "\n# lighting = " not in case.text(), f"lighting/server: {lines}")
		return
	# (Android's: with bgfx, asked at run time, lighting_config.c)
	effects = kind != "console"
	check('\n# lighting = "enhanced"\n' in case.text(), "lighting: not in a new file")
	check(values == {"display.lighting": "enhanced", "display.doors_block_light": "true",
		"display.per_pixel_lighting": "false"}, f"lighting: {values}")
	check(len(lines) == 1 and lines[0].startswith("lighting: at=boot level=enhanced ") and "(" not in lines[0],
		f"lighting: boot {lines}")
	_, output = case.run("lighting")
	knobs = re.findall(r"^lighting_knob=(.*)$", output, re.M)
	glow = "display.glow" in knobs
	check(("display.light_effects" in knobs) == effects and "display.doors_block_light" in knobs and
		"display.per_pixel_lighting" in knobs, f"lighting: knobs {knobs}")
	check("lighting_shown=enhanced" in output and "log: lighting: at=map level=enhanced" in output, f"lighting: {output}")

	# Max, then a setting by hand: CUSTOM; Max again sets it back
	_, output = case.run("lighting", "max")
	check("lighting_shown=max" in output and "preset_shown=custom" in output, f"lighting/max: {output}")
	values, _ = case.get("display.per_pixel_lighting", "display.doors_block_light")
	check(values == {"display.per_pixel_lighting": "true", "display.doors_block_light": "true"}, f"lighting/max: {values}")
	_, output = case.run("write", "display.doors_block_light", "false")
	check("lighting: change doors_block_light=true->false(hand)" in lighting_lines(output), f"lighting/hand: {output}")
	_, output = case.run("lighting")
	check("lighting_shown=custom" in output, f"lighting/hand: {output}")
	_, output = case.run("lighting", "max")
	values, _ = case.get("display.doors_block_light")
	check("lighting_shown=max" in output and values["display.doors_block_light"] == "true", f"lighting/max again: {output}")
	# Xbox
	_, output = case.run("lighting", "xbox")
	values, _ = case.get("display.per_pixel_lighting", "display.doors_block_light", *(["display.light_effects"] if effects else []))
	check("lighting_shown=xbox" in output and values["display.doors_block_light"] == "false" and
		values["display.per_pixel_lighting"] == "false" and values.get("display.light_effects", "off") == "off",
		f"lighting/xbox: {values}")
	# a preset chosen sets the lighting again
	_, output = case.run("preset", "chupathingy")
	_, output = case.run("lighting")
	check("lighting_shown=enhanced" in output and "preset_shown=chupathingy" in output, f"lighting/preset: {output}")
	check("\nlighting = " not in case.text(), "lighting/preset: the level left in the file")

	# the Xbox preset gives Xbox; Performance keeps Enhanced, its light effects off
	case = Case(program, directory / "lighting_presets")
	case.get("display.lighting")
	_, output = case.run("preset", "xbox")
	_, output = case.run("lighting")
	check("lighting_shown=xbox" in output and "preset_shown=xbox" in output, f"lighting/xbox preset: {output}")
	_, output = case.run("preset", "performance")
	values, _ = case.get("display.lighting", *(["display.light_effects"] if effects else []))
	_, output = case.run("lighting")
	check(values.get("display.lighting") == "enhanced" and values.get("display.light_effects", "off") == "off",
		f"lighting/performance: {values}")
	check(f"lighting_shown={'custom' if effects else 'enhanced'}" in output and "preset_shown=performance" in output,
		f"lighting/performance: {output}")
	# (a level chosen comes before Performance's light)
	_, output = case.run("lighting", "enhanced")
	values, _ = case.get(*(["display.light_effects"] if effects else ["display.lighting"]))
	check("lighting_shown=enhanced" in output and values.get("display.light_effects", "auto") == "auto",
		f"lighting/performance chosen: {output} {values}")
	check(("preset_shown=custom" if effects else "preset_shown=performance") in output,
		f"lighting/performance chosen: {output}")

	# files from before display.lighting: the level the settings make is
	# shown, the preset's is kept, and nothing is written
	cases = [
		# (without the glow, Max is Enhanced with per-pixel lighting; with it,
		# Max has the glow on too, so CUSTOM)
		("per_pixel", {"display.per_pixel_lighting": "true"}, None, "enhanced", "custom" if glow else "max"),
	]
	if effects:
		cases += [("doors_off", {"display.doors_block_light": "false"}, None, "enhanced", "custom")]
	if effects:
		cases += [
			("retail", {"display.light_effects": '"off"', "display.doors_block_light": "false"}, None, "enhanced", "xbox"),
			("xbox_doors", {"display.doors_block_light": "true"}, '"xbox"', "xbox", "custom"),
		]
	else:
		cases += [("retail", {"display.doors_block_light": "false"}, None, "enhanced", "xbox")]
	for name, knobs_set, preset, level, shown in cases:
		case = Case(program, directory / f"lighting_old_{name}")
		text = fresh_file(case, kind)
		text = re.sub(r"^# How the game is lit\..*?\n# lighting = [^\n]*\n", "", text, count=1, flags=re.M | re.S)
		check(not re.search(r"^#? ?lighting = ", text, re.M), f"lighting/old/{name}: the old file has display.lighting")
		if preset:
			text = re.sub(r"^# preset = .*$", f"preset = {preset}", text, count=1, flags=re.M)
		for knob, value in knobs_set.items():
			key = knob.split(".", 1)[1]
			text, count = re.subn(rf"^# {key} = .*$", f"{key} = {value}", text, count=1, flags=re.M)
			check(count == 1, f"lighting/old/{name}: no {knob} line")
		case.path.write_text(text)
		names = ("display.light_effects", "display.doors_block_light", "display.per_pixel_lighting")
		values, _ = case.get("display.lighting", *names)
		check(values["display.lighting"] == level, f"lighting/old/{name}: {values}")
		for knob, value in knobs_set.items():
			check(values[knob] == value.strip('"'), f"lighting/old/{name}: the player's {knob} lost: {values}")
		_, output = case.run("lighting")
		check(f"lighting_shown={shown}" in output, f"lighting/old/{name}: shown {output}")
		check(not re.search(r"^lighting = ", case.text(), re.M),
			f"lighting/old/{name}: {re.findall(r'^.*lighting = .*$', case.text(), re.M)}")
		text = case.text()
		case.get("display.lighting")
		check(case.text() == text, f"lighting/old/{name}: the file changed on the next start")


# the lighting's settings an older file may have set by hand (test_lighting_older_values)
LIGHTING_SETTINGS = ("display.light_effects", "display.doors_block_light", "display.per_pixel_lighting", "display.glow",
	"display.glow_intensity", "display.ray_tracing")
LIGHTING_HANDS = ({}, {"display.light_effects": '"low"'}, {"display.doors_block_light": "true"},
	{"display.doors_block_light": "false"}, {"display.per_pixel_lighting": "true"}, {"display.glow": '"on"'},
	{"display.glow": '"on"', "display.per_pixel_lighting": "true"}, {"display.glow_intensity": "0.9"},
	{"display.ray_tracing": '"shadows"'}, {"display.light_effects": '"off"', "display.doors_block_light": "false"})


def same_value(value, wanted):
	try:
		return float(value) == float(wanted)
	except (TypeError, ValueError):
		return value == wanted


def test_lighting_older_values(program, directory, kind):
	"""A file from before display.lighting (v0.9.2's: display.look,
	tuning.preset, the lighting's settings set by hand) keeps every lighting
	setting what it was: the player's own value, else Performance's where
	"potato" set one, else the old look's (the Xbox look's lighting is the
	"xbox" level's, the light effects off and light through doors), else the
	default. The next start changes nothing."""
	def preset_case(name, preset):
		case = Case(program, directory / f"lighting_values_{name}")
		if kind == "xbox":
			case.path = case.folder / "d:\\config.toml"
		if preset:
			set_look_file(case, kind, {"display.preset": f'"{preset}"'})
		return case
	case = preset_case("fresh", None)
	text = fresh_file(case, kind)
	values, _ = case.get(*LIGHTING_SETTINGS)
	names = [name for name in LIGHTING_SETTINGS if name in values]
	# (those an older file could set: the ones its text has)
	settable = [name for name in names if re.search(rf"^# {name.split('.', 1)[1]} = ", text, re.M)]
	check("display.doors_block_light" in names, f"lighting/values: {names}")
	own_xbox = case.get("display.preset")[0]["display.preset"] == "xbox"
	reference = {preset: preset_case(preset, preset).get(*names)[0] for preset in ("xbox", "chupathingy", "performance")}
	_, output = preset_case("tuning", None).run("tuning")
	sets = set(re.findall(r"^performance\.([a-z_.]+)=", output, re.M))
	for number, (look, tuning, hand) in enumerate(itertools.product((None, "xbox", "chupathingy"), (None, "potato"),
		LIGHTING_HANDS)):
		hand = {name: value for name, value in hand.items() if name in settable}
		label = f"lighting/values/{look}/{tuning}/{'+'.join(hand) or 'none'}"
		case = preset_case(str(number), None)
		old_preset_file(case, kind, look, tuning, hand)
		values, _ = case.get(*names)
		xbox_look = look == "xbox" or (look is None and own_xbox)
		for name in names:
			if name in hand:
				wanted = hand[name].strip('"')
			elif tuning == "potato" and name in sets:
				wanted = reference["performance"][name]
			else:
				wanted = reference["xbox" if xbox_look else "chupathingy"][name]
				if xbox_look and name == "display.doors_block_light":
					check(wanted == "false", f"{label}: the Xbox look's doors {wanted}")
			check(same_value(values[name], wanted), f"{label}: {name} is {values[name]}, not {wanted} ({values})")
		text = case.text()
		case.get(*names)
		check(case.text() == text, f"{label}: the file changed on the next start")

	# the preset changed after such a file's first start: the level its
	# hand-set lighting makes is never written, so it is not the player's
	# and Performance's (or Xbox's) light comes as before. The ways: the
	# file edited, HALO_PRESET, HALO_TUNING_PRESET, and on the Steam Link
	# the answer to the new defaults' question
	# (the lighting's own settings on this build)
	knobs = [name for name in re.findall(r"^lighting_knob=(.+)$", preset_case("knobs", None).run("lighting")[1], re.M)
		if name in names]
	later = [("file", "performance", None, None), ("file_xbox", "xbox", None, None),
		("env", "performance", {"HALO_PRESET": "performance"}, None),
		("env_xbox", "xbox", {"HALO_PRESET": "xbox"}, None),
		("env_potato", "performance", {"HALO_TUNING_PRESET": "potato"}, None)]
	tried = []
	if kind == "steamlink":
		later += [("answer_new", "performance", None, "new"), ("answer_keep", "chupathingy", None, "keep")]
	for hand in ({"display.per_pixel_lighting": "true"},
		{"display.per_pixel_lighting": "true", "display.doors_block_light": "false"},
		{"display.doors_block_light": "false"}, {"display.light_effects": '"off"', "display.doors_block_light": "false"},
		{"display.glow": '"on"', "display.per_pixel_lighting": "true"}):
		hand = {name: value for name, value in hand.items() if name in settable}
		# (one a build cannot set in full may be another's)
		if not hand or hand in tried:
			continue
		tried.append(hand)
		for way, preset, environment, answer in later:
			label = f"lighting/later/{'+'.join(hand)}/{way}"
			case = preset_case(f"later_{way}_{'_'.join(name.split('.')[1] for name in hand)}", None)
			old_preset_file(case, kind, None, None, hand)
			if kind == "steamlink":
				# (as v0.9.2 wrote it, answered for its own question: asked once)
				case.path.write_text(re.sub(r"^# defaults_answered = .*$", "defaults_answered = 11", case.text(),
					flags=re.M))
			case.get(*names)
			case.get(*names)
			check(not re.search(r"^lighting = ", case.text(), re.M), f"{label}: the level written "
				f"{re.findall(r'^.*lighting = .*$', case.text(), re.M)}")
			if way.startswith("file"):
				case.path.write_text(case.text().replace("\n[display]\n", f'\n[display]\npreset = "{preset}"\n', 1))
			if answer:
				check(pending(case)[0] == 1, f"{label}: not asked")
				case.run("answer", answer)
			for start in range(2):
				values, _ = case.run("get", *names, environment_extra=environment)
				for name in names:
					wanted = hand[name].strip('"') if name in hand else reference[preset][name]
					check(same_value(values[name], wanted),
						f"{label}/{start}: {name} is {values[name]}, not {wanted} ({values})")
		# HALO_LIGHTING is the player's: it comes before Performance's light
		# (where there is display.lighting: not on the original Xbox)
		if kind == "xbox":
			continue
		case = preset_case(f"later_lighting_{'_'.join(name.split('.')[1] for name in hand)}", None)
		old_preset_file(case, kind, None, None, hand)
		case.get(*names)
		values, _ = case.run("get", *knobs, environment_extra={"HALO_PRESET": "performance", "HALO_LIGHTING": "enhanced"})
		for name in knobs:
			wanted = hand[name].strip('"') if name in hand else reference["chupathingy"][name]
			check(same_value(values[name], wanted), f"lighting/later/HALO_LIGHTING: {name} is {values[name]}, not {wanted}")


def test_xbox_look(program, directory):
	"""The original Xbox starts at the Xbox look: the scoreboard's panel off
	(its other look setting, the HUD's margins, the Xbox's own already); "chupathingy" turns it on, and a hand value
	wins either way."""
	case = Case(program, directory / "xbox_look")
	case.path = case.folder / "d:\\config.toml"
	text = fresh_file(case, "xbox")
	check('# preset = "xbox"' in text, "xbox/look: not in its file")
	values, output = case.get("display.preset", "display.scoreboard_background")
	check(values == {"display.preset": "xbox", "display.scoreboard_background": "false"}, f"xbox/look: {values}")
	lines = look_lines(output)
	# (its HUD's margins are the Xbox's own already: unmarked)
	check(lines == ["look: at=boot look=xbox scoreboard_panel=false(look) safe_zone=xbox"], f"xbox/look: {lines}")
	case.path.write_text(re.sub(r'^# preset = .*$', 'preset = "chupathingy"', text, flags=re.M))
	values, _ = case.get("display.scoreboard_background")
	check(values["display.scoreboard_background"] == "true", f"xbox/look: chupathingy {values}")
	case.path.write_text(re.sub(r'^# scoreboard_background = .*$', 'scoreboard_background = true', text, flags=re.M))
	values, _ = case.get("display.scoreboard_background")
	check(values["display.scoreboard_background"] == "true", f"xbox/look: hand {values}")


DRAWING_KNOBS = ("tuning.particle_thinning", "tuning.effects", "tuning.shadow_pixels", "tuning.object_cull_pixels")


def test_xbox_tuning(program, directory):
	"""The original Xbox's [tuning]: config.toml is its only screen. The
	knobs it has are in its file (tuning.texture_cache its own, and
	display.particle_limit at its pool's 1024), the ones it hasn't are not;
	its presets are its own column, below its own limits, and each sets
	something (none says it changes nothing); the texture cache is "auto"
	or MB in range."""
	case = Case(program, directory / "xbox_tuning")
	case.path = case.folder / "d:\\config.toml"
	text = fresh_file(case, "xbox")
	for line in ('# preset = "xbox"', '# present_mode = "vblank"', '# texture_cache = "auto"', "# particle_limit = 1024"):
		check(line in text, f"xbox/tuning: no {line}")
	check("particle_ticks" not in text and "shadow_resolution" not in text and "light_effects" not in text,
		"xbox/tuning: a desktop knob in the file")
	values, output = case.get("display.dynamic_light_limit")
	lines = tuning_lines(output)
	check(re.fullmatch(rf"tuning: at=boot {TUNING_SUMMARY}", lines[0]), f"xbox/tuning: {lines}")
	check(set(tuning_knobs(lines[0])) == {"preset", "lights", "specular", "particles", "present", "thinning", "effects",
		"shadow_pixels", "cull_pixels", "texture_cache"}, f"xbox/tuning: knobs {lines[0]}")
	check(lines[1] == "tuning: differs from the defaults: none", f"xbox/tuning: xbox {lines}")
	own = int(values["display.dynamic_light_limit"])
	for texture, wanted, source in (('"auto"', "auto", "(hand)"), ('"24"', "24", "(hand)"), ('"4"', "19", "(clamped)"),
			('"600"', "512", "(clamped)"), ('"lots"', "auto", "(invalid)")):
		text = re.sub(r"^#? ?texture_cache = .*$", f"texture_cache = {texture}", case.text(), flags=re.M)
		text = re.sub(r"^#? ?preset = .*$", 'preset = "xbox"', text, flags=re.M)
		case.path.write_text(text)
		values, output = case.get("tuning.texture_cache", "display.dynamic_light_limit")
		knobs = tuning_knobs(next(line for line in tuning_lines(output) if line.startswith("tuning: at=boot")))
		check(values["tuning.texture_cache"] == wanted and knobs["texture_cache"] == (wanted, source),
			f"xbox/tuning: texture_cache {texture}: {values} {knobs}")
		differs = next(line for line in tuning_lines(output) if line.startswith("tuning: differs"))
		check(("texture_cache=" in differs) == (wanted != "auto"), f"xbox/tuning: {differs}")
		# (the Xbox preset leaves the lights at the console's own)
		lights = int(values["display.dynamic_light_limit"])
		check(own == 8 and lights == 8 and knobs["lights"][1] != "(preset)", f"xbox/tuning: lights {lights}, own {own}")
		check(not any("changes nothing" in line for line in tuning_lines(output)), f"xbox/tuning: {tuning_lines(output)}")
	# each preset's own values on the Xbox, every one marked as the preset's
	wanted = {
		'"performance"': {"display.dynamic_light_limit": "2", "display.specular_light_limit": "1",
			"display.particle_limit": "512", "tuning.particle_thinning": "2", "tuning.effects": "minimal",
			"tuning.shadow_pixels": "120", "tuning.object_cull_pixels": "8", "tuning.present_mode": "vblank"},
		'"xbox"': {"display.dynamic_light_limit": "8", "display.specular_light_limit": "2",
			"display.particle_limit": "1024", "tuning.particle_thinning": "1", "tuning.effects": "full",
			"tuning.shadow_pixels": "30", "tuning.object_cull_pixels": "0", "tuning.present_mode": "vblank"},
	}
	for preset, settings in wanted.items():
		text = re.sub(r"^#? ?texture_cache = .*$", '# texture_cache = "auto"', case.text(), flags=re.M)
		text = re.sub(r"^#? ?preset = .*$", f"preset = {preset}", text, flags=re.M)
		case.path.write_text(text)
		values, output = case.get(*settings)
		check(values == settings, f"xbox/tuning: {preset}: {values}")
		lines = tuning_lines(output)
		check(not any("changes nothing" in line for line in lines), f"xbox/tuning: {preset}: {lines}")
		differs = next(line for line in lines if line.startswith("tuning: differs"))
		if preset == '"xbox"':
			check(differs == "tuning: differs from the defaults: none", f"xbox/tuning: {preset}: {differs}")
		else:
			check(differs.startswith(f"tuning: differs from the defaults: preset={preset.strip(chr(34))} ") and
				"lights=" in differs and "(preset)" in differs and "(hand)" not in differs,
				f"xbox/tuning: {differs}")
	# the player's own value wins over the Xbox's Performance
	text = re.sub(r"^#? ?particle_limit = .*$", "particle_limit = 768", case.text(), flags=re.M)
	text = re.sub(r"^#? ?preset = .*$", 'preset = "performance"', text, flags=re.M)
	case.path.write_text(text)
	values, output = case.get("display.particle_limit", "display.dynamic_light_limit")
	knobs = tuning_knobs(next(line for line in tuning_lines(output) if line.startswith("tuning: at=boot")))
	check(values == {"display.particle_limit": "768", "display.dynamic_light_limit": "2"} and
		knobs["particles"] == ("768", "(hand)") and knobs["lights"] == ("2", "(preset)"), f"xbox/tuning: hand {values} {knobs}")
	# (out of the pool: held at 1024)
	case.path.write_text(re.sub(r"^particle_limit = .*$", "particle_limit = 4096", case.text(), flags=re.M))
	values, output = case.get("display.particle_limit")
	check(values["display.particle_limit"] == "1024" and
		any("display.particle_limit = 4096 is out of 0 to 1024" in line for line in tuning_lines(output)),
		f"xbox/tuning: particles {values} {tuning_lines(output)}")


def test_xbox_retired_console_settings(program, directory):
	"""console.simulate_64mb and console.large_caches, retired with nothing
	in their place (config_renamed in port_config.c): a new Xbox file does not
	list them, and an older one that has them loads without a word about an
	unknown setting, their lines (help text too) taken out once."""
	case = Case(program, directory / "xbox_retired")
	case.path = case.folder / "d:\\config.toml"
	text = fresh_file(case, "xbox")
	check("simulate_64mb" not in text and "large_caches" not in text, "xbox/retired: a new file lists them")
	old = ("\n# No longer used. A devkit gets 64 MB from the XBE's own flag now, set\n"
		"# with tools/xbox_package.py --devkit-64mb.\nsimulate_64mb = true\n"
		"\n# No longer used. A console with 128 MB or more gets the larger caches\n"
		"# on its own now (console.memory_class).\n# large_caches = false\n")
	check("\n[console]\n" in text, "xbox/retired: no [console]")
	case.path.write_text(text.replace("\n[console]\n", "\n[console]\n" + old, 1))
	values, output = case.get("console.debug_geometry")
	check("unknown setting" not in output and "cannot be read" not in output, f"xbox/retired: {output}")
	after = case.text()
	check("simulate_64mb" not in after and "large_caches" not in after and "No longer used" not in after,
		"xbox/retired: the old lines stay")
	case.get("console.debug_geometry")
	check(case.text() == after, "xbox/retired: the file changed on the next start")


def test_xbox_follows_new_defaults(program, directory):
	"""The original Xbox has no screen to ask about new defaults on: a file it
	wrote before one changed, the setting commented out at the old default,
	follows the new one (an Xbox that ran an earlier build kept waiting for a
	second player, warthog-xbox#106), and nothing is left pending; a value the
	file names keeps."""
	case = Case(program, directory / "xbox_follow")
	# (the Xbox's file is d:\\config.toml, which here is that name in the
	# folder the test runs in)
	case.path = case.folder / "d:\\config.toml"
	text = fresh_file(case, "xbox")
	for key, old in (("start_with_one_player", "false"), ("follow_camera", '"long_waits"'),
			("widescreen", '"dashboard"')):
		text = re.sub(rf"^# {key} = .*$", f"# {key} = {old}", text, flags=re.M)
	case.path.write_text(text)
	count, output = pending(case)
	check(count == 0, f"xbox/follow: asked: {count} {output}")
	values, _ = case.get("game.start_with_one_player", "display.follow_camera", "display.widescreen")
	check(values["game.start_with_one_player"] == "true" and values["display.follow_camera"] == "off" and
		values["display.widescreen"] == "off", f"xbox/follow: {values}")
	case = Case(program, directory / "xbox_chosen")
	case.path = case.folder / "d:\\config.toml"
	text = fresh_file(case, "xbox")
	text = re.sub(r"^# start_with_one_player = .*$", "start_with_one_player = false", text, flags=re.M)
	text = re.sub(r"^# widescreen = .*$", 'widescreen = "dashboard"', text, flags=re.M)
	case.path.write_text(text)
	values, _ = case.get("game.start_with_one_player", "display.widescreen")
	check(values["game.start_with_one_player"] == "false" and values["display.widescreen"] == "dashboard",
		f"xbox/chosen: {values}")

# ---------- one home for each setting (the menus, the Guide, the setup
# screen), and the setup screen's ALL


def all_lines(output):
	"""settings_rows_test's all: key -> ("listed", label, value, help, shown
	now) or (why it's out,)"""
	return {key: tuple(text.split("|")) for key, text in re.findall(r"^([a-z_]+\.[a-z_0-9]+)\.all=(.*)$", output, re.M)}


def file_lines(text, key):
	"""a key's lines in config.toml, written or commented out"""
	name = key.split(".", 1)[1]
	return re.findall(rf"^\s*#?\s*{name}\s*=.*$", text, re.M)


def test_rows_all(program, directory, kind):
	"""The setup screen's ALL (settings_rows.c's settings_all_*): every
	setting of the build's table is listed there, or has a row on another
	place of the setup screen, or is left out with a reason (debug.* gated,
	console.* a console's, text, a key, retired, LIGHTING's...). A listed
	row has a short label and help; each step writes what config_write (or
	a page's row) writes for that value, its values go round, and Y puts
	the default back as config_reset does. The builds with the setup screen
	(launcher.h's HALO_LAUNCHER), and Android's, whose Guide has ALL in its
	place (settings_rows.h's SETTINGS_ALL_IN_GUIDE): there a setting ALL
	lists is on no other page of the Guide's SETTINGS. Not a console's."""
	if kind == "console":
		return
	case = Case(program, directory / "all")
	fresh_file(case, kind)
	fresh = case.text()
	_, output = case.run("rows", "all")
	rows = all_lines(output)
	check(rows, f"all/{kind}: nothing: {output[-400:]}")
	listed = {key: row for key, row in rows.items() if row[0] == "listed"}
	check(listed, f"all/{kind}: no setting listed")
	for key, row in rows.items():
		check(row[0] != "no row yet", f"all/{kind}: {key} has no label in settings_rows.c's all_settings, "
			"and no reason in all_left_out")
		if key.startswith(("debug.", "console.")):
			check(row[0] != "listed", f"all/{kind}: {key} listed")
	_, homes_output = case.run("rows", "homes")
	layer = "guide" if kind == "android" else "setup"
	setup_homes = {key for key, place in re.findall(rf"^([a-z_]+\.[a-z_0-9]+)\.home={layer}:(.*)$", homes_output,
		re.M) if place != "ALL"}
	for key, row in listed.items():
		_, label, value, help_text, _ = row
		check(key not in setup_homes, f"all/{kind}: {key} is on another tab too")
		check(label and len(label) <= 22 and label == label.upper() and "." not in label and "_" not in label,
			f"all/{kind}: {key}'s label {label!r}")
		check(help_text and len(help_text) <= 100 and not re.search(r"\b[a-z_]+\.[a-z_]{2,}", help_text),
			f"all/{kind}: {key}'s help {help_text!r}")
		check(value, f"all/{kind}: {key} shows no value")
	# (the reasons a setting is out, for the record)
	reasons = {}
	for key, row in rows.items():
		if row[0] != "listed":
			reasons.setdefault(row[0], []).append(key)
	(directory / "all_reasons.txt").write_text("".join(f"{reason}: {' '.join(keys)}\n"
		for reason, keys in sorted(reasons.items())))
	# (each listed setting: its steps all the way round, in one run; its
	# first step written as the page's row or config_write writes that
	# value; then Y, as the default is put back)
	for key in listed:
		case.path.write_text(fresh)
		_, output = case.run("rows", "value", key)
		page_row = row_values(output).get(key)
		# (enough steps to come round: the mouse's sensitivities have 80)
		_, output = case.run("rows", *(["allstep", key, "1"] * 100))
		shown = re.findall(rf"^{re.escape(key)}\.allvalue=(.*)$", output, re.M)
		check(len(shown) == 100 and shown[0] != listed[key][2], f"all/{kind}/{key}: a step changes nothing: {shown[:3]}")
		check(listed[key][2] in shown, f"all/{kind}/{key}: its values don't come round to {listed[key][2]}: {shown}")
		case.path.write_text(fresh)
		_, output = case.run("rows", "allstep", key, "1")
		after = case.text()
		other = Case(program, directory / "all_other")
		other.path.write_text(fresh)
		if page_row:
			# (a page's row: the same as its own step on the same file)
			other.run("rows", "change", key, "1")
			check(other.text() == after, f"all/{kind}/{key}: ALL's step and the row's differ")
		else:
			check("allstep=1" in output, f"all/{kind}/{key}: not written: {output}")
			written = [line for line in file_lines(after, key) if not line.lstrip().startswith("#")]
			check(written, f"all/{kind}/{key}: no line written")
			value = written[-1].split("=", 1)[1].strip().strip('"')
			other.run("write", key, value)
			check(other.text() == after, f"all/{kind}/{key}: ALL's step and config_write {value} differ")
		case.run("rows", "allreset", key)
		other.path.write_text(after)
		if page_row:
			other.run("rows", "reset", key)
		else:
			other.run("reset", key)
		check(other.text() == case.text(), f"all/{kind}/{key}: ALL's Y and the default differ")


def test_rows_homes(program, directory, kind):
	"""A setting shows once in the Guide's SETTINGS and once on the setup
	screen (its tabs, PLAY, PATHS and ALL), never twice in one."""
	case = Case(program, directory / "homes")
	fresh_file(case, kind)
	_, output = case.run("rows", "homes")
	places = {}
	for key, layer, place in re.findall(r"^([a-z_]+\.[a-z_0-9]+)\.home=(\w+):(.*)$", output, re.M):
		places.setdefault((layer, key), []).append(place)
	check(places, f"homes/{kind}: none: {output[-400:]}")
	for (layer, key), where in places.items():
		check(len(where) == 1, f"homes/{kind}: {key} twice in the {layer}: {where}")
	for key in ("launcher.mode", "paths.data"):
		check(("setup", key) not in places, f"homes/{kind}: {key} on a tab and on its own row")


def menus_rows():
	"""the menus' rows of config.toml's settings, by menu engine: (engine,
	platform or None, key, where)"""
	sys.path.insert(0, str(ROOT / "tools"))
	import port_settings
	rows = []

	def screen_rows(name, spec):
		for row in spec["rows"]:
			yield "main", row
		for view, _, _, view_rows in spec.get("views", []):
			for row in view_rows:
				yield view, row

	for name, spec in [*port_settings.SCREENS.items(), *port_settings.CHUPATHINGY_ONLY.items()]:
		for view, row in screen_rows(name, spec):
			if row[1] and not row[1].startswith(("site.", "profile.")):
				rows.append(("widgets", row[4], row[1], f"{name}/{view}"))
	for view, view_rows in (("mouse", port_settings.MOUSE_ROWS), ("gamepad", port_settings.GAMEPAD_ROWS),
			("gyro", port_settings.GYRO_ROWS)):
		for row in view_rows:
			if not row[1].startswith("profile."):
				rows.append(("widgets", row[4], row[1], f"controls_setup/{view}"))
	# (the overlay's pages, menu_screens.c's lists, and Delta Profile's
	# privacy rows, profile_screen.c's, which every menu set shows)
	screens = (ROOT / "port/common/ui/game/menu_screens.c").read_text()
	for name, body in re.findall(r"static char const \*const (\w+)\[\] =\s*\{(.*?)\};", screens, re.S):
		for key in re.findall(r'"([a-z_]+\.[a-z_0-9]+)"', body):
			rows.append(("overlay", None, key, name))
	profile = (ROOT / "port/linux/game/profile_screen.c").read_text()
	body = profile[profile.index("privacy_rows[] ="):]
	body = body[:body.index("};")]
	for key in re.findall(r'_privacy_game, "([a-z_]+\.[a-z_0-9]+)"', body):
		rows.append(("overlay", None, key, "delta_profile/privacy"))
	return rows


def test_menus_one_home():
	"""A setting has one row in the menus: never twice in one menu engine's
	pages (the widgets' XML of tools/port_settings.py, the overlay's
	menu_screens.c) on any platform. The Delta Profile's Privacy has the
	profile's own; the stats sent and Discord's status are Network Setup's."""
	rows = menus_rows()
	for engine in ("widgets", "overlay"):
		for platform in ("desktop", "android", "switch", "console"):
			seen = {}
			for row_engine, row_platform, key, where in rows:
				if row_engine != engine or (row_platform and platform not in row_platform.split()):
					continue
				seen.setdefault(key, []).append(where)
			for key, where in seen.items():
				check(len(where) == 1, f"menus/{engine}/{platform}: {key} in {where}")


# the settings whose homes list values that differ on purpose
VALUE_LISTS_APART = {
	# (the display's own sizes: menu_tags.c and the platform list them)
	"display.resolution": "the display's resolutions",
	"display.window_size": "the display's window sizes",
	# (the Guide's row is display.hdr and display.hdr_output as one; the
	# menus' page has display.hdr alone, and HDR DISPLAY a row of its own)
	"display.hdr": "two settings in one row",
}


def menu_controls_lists():
	"""port/common/ui/game/menu_controls.c's settings (the overlay's Controls
	page): key -> its values ("%25:200:5" a percent's, as fractions)"""
	text = (ROOT / "port/common/ui/game/menu_controls.c").read_text()
	# (a macro's string may go on over lines: "a|b" \ "c")
	macros = {name: "".join(re.findall(r'"([^"]*)"', value)) for name, value in
		re.findall(r'^#define (\w+) ((?:\\\n\s*)?"[^"]*"(?: \\\n\s*"[^"]*")*)$', text, re.M)}
	body = text[text.index("static struct setting const settings[] ="):]
	body = body[:body.index("\n};")]
	lists = {}
	for key, values in re.findall(r'\{ _setting_\w+, "[^"]*", "([a-z_]+\.[a-z_0-9]+)",\s*"[^"]*",\s*([^,]+),', body):
		joined = "".join(macros[part] if part in macros else part.strip('"') for part in
			re.findall(r'"[^"]*"|\w+', values))
		items = []
		for item in joined.split("|"):
			percent = re.fullmatch(r"%(\d+):(\d+):(\d+)", item)
			if percent:
				first, last, step = map(int, percent.groups())
				items += [f"{value / 100:g}" for value in range(first, last + 1, step)]
			else:
				items.append(item)
		lists[key] = items
	return lists


def test_value_lists_agree(program, directory, kind):
	"""#2563: a setting offers the same values wherever it has a row: the
	Guide's and the setup screen's rows (settings_rows.c), ALL's own list,
	the menus' pages of widgets (tools/port_settings.py) on the build's
	platform, and the overlay's Controls page (menu_controls.c). Numbers
	compare as numbers, ON/OFF as true/false; the lists apart on purpose are
	VALUE_LISTS_APART's. A --console-limits build's Forge rows stop at its
	caps (forge.h)."""
	case = Case(program, directory / "value_lists")
	fresh_file(case, kind)
	_, output = case.run("rows", "valuelists")
	homes = {}
	for key, home, values in re.findall(r"^([a-z_]+\.[a-z_0-9]+)\.(row|all)values=(.*)$", output, re.M):
		homes.setdefault(key, {})[f"settings_rows.c's {home}"] = values.split("|")
	check(homes, f"value_lists/{kind}: none: {output[-400:]}")
	platform = {"android": "android", "console": "console"}.get(kind, "desktop")
	sys.path.insert(0, str(ROOT / "tools"))
	import port_settings
	widget_rows = []
	for name, spec in [*port_settings.SCREENS.items(), *port_settings.CHUPATHINGY_ONLY.items()]:
		widget_rows += [(name, row) for row in spec["rows"]]
		widget_rows += [(f"{name}/{view}", row) for view, _, _, view_rows in spec.get("views", []) for row in view_rows]
	for view, view_rows in (("mouse", port_settings.MOUSE_ROWS), ("gamepad", port_settings.GAMEPAD_ROWS),
			("gyro", port_settings.GYRO_ROWS)):
		widget_rows += [(f"controls_setup/{view}", row) for row in view_rows]
	for where, row in widget_rows:
		if row[1] and isinstance(row[2], list) and (not row[4] or platform in row[4].split()):
			homes.setdefault(row[1], {})[f"port_settings.py's {where}"] = [value for _, value in row[2]]
	if platform != "console":
		for key, values in menu_controls_lists().items():
			homes.setdefault(key, {})["menu_controls.c"] = values

	def normal(value):
		value = {"on": "true", "off": "false", "yes": "true", "no": "false"}.get(value.lower(), value.lower())
		try:
			return f"{float(value):g}"
		except ValueError:
			return value

	compared = 0
	for key, where in sorted(homes.items()):
		if len(where) < 2 or key in VALUE_LISTS_APART or key.startswith("profile."):
			continue
		compared += 1
		lists = {home: {normal(value) for value in values} for home, values in where.items()}
		# (V-SYNC's ADAPTIVE: only where the build has tuning.present_mode;
		# the menus' page leaves it out there at run time, setting_load)
		if key == "display.vsync" and "adaptive" not in lists.get("settings_rows.c's row", {"adaptive"}):
			lists = {home: values - {"adaptive"} for home, values in lists.items()}
		first = next(iter(lists))
		for home, values in lists.items():
			check(values == lists[first], f"value_lists/{kind}: {key}: {first} has {sorted(lists[first])}, "
				f"{home} {sorted(values)}")
	check(compared >= 10, f"value_lists/{kind}: only {compared} settings with two homes compared")
	forge = (ROOT / "port/linux/game/forge.h").read_text()
	limits = forge[forge.index("#ifdef HALO_CONSOLE_LIMITS"):]
	limits = limits[:limits.index("#endif")]
	console, desktop = limits.split("#else")
	caps = console if "-DHALO_CONSOLE_LIMITS" in DEFINES[kind] else desktop
	for key, name in (("game.forge_objects", "OBJECTS"), ("game.forge_ai", "AI")):
		values = homes.get(key, {}).get("settings_rows.c's all")
		if not values:
			continue
		cap = int(re.search(rf"FORGE_BUILD_MAXIMUM_{name} (\d+)", caps).group(1))
		least = int(re.search(rf"#define FORGE_MINIMUM_{name} (\d+)", forge).group(1))
		numbers = [int(value) for value in values]
		check(min(numbers) == least and max(numbers) == cap,
			f"value_lists/{kind}: {key} offers {values}, the build takes {least} to {cap}")
	# (#2744: a --console-limits build holds 1024 particles at most,
	# halo_port_capacity.h's HALO_PORT_MAXIMUM_PARTICLES)
	if "-DHALO_CONSOLE_LIMITS" in DEFINES[kind]:
		values = homes.get("display.particle_limit", {}).get("settings_rows.c's all")
		check(bool(values) and max(int(value) for value in values) == 1024,
			f"value_lists/{kind}: display.particle_limit offers {values}, the build takes 1024 at most")


def test_all_table_keys():
	"""settings_rows.c's ALL tables name settings the table has, and each
setting's section is one of config.toml's (ALL lists by them)."""
	config = (ROOT / "port/linux/src/port_config.c").read_text()
	names = set(re.findall(r'^\t\{ "([a-z_]+\.[a-z_0-9]+)", _config', config, re.M))
	sections = config[config.index("} config_sections[] ="):]
	sections = set(re.findall(r'^\t\{ "([a-z_]+)", [01],', sections[:sections.index("};")], re.M))
	for name in names:
		check(name.split(".", 1)[0] in sections, f"all: {name}'s section isn't in config_sections")
	rows = (ROOT / "port/linux/src/settings_rows.c").read_text()
	block = rows[rows.index("all_settings[] ="):]
	for key in re.findall(r'^\t\{ "([a-z_]+\.[a-z_0-9]+)", "', block, re.M):
		check(key in names, f"all: {key} is in settings_rows.c's ALL tables, not in port_config.c's")



def run_tests(lines, label, tests, *arguments):
	"""Each test with arguments, its line ("ok   label: name", or FAIL with
	what failed) added to lines."""
	for test in tests:
		try:
			test(*arguments)
			lines.append(f"ok   {label}{test.__name__}")
		except AssertionError as error:
			lines.append(f"FAIL {label}{test.__name__}: {error}")


# (each part below builds its own programs in a folder of its own and runs
# their tests in a process of its own: main runs them side by side, one for
# each core, and prints each part's lines in this order)

def part_xbox(cc, directory):
	lines = []
	program = build(cc, "xbox", directory / "xbox")
	run_tests(lines, "xbox: ", (test_xbox_follows_new_defaults, test_xbox_tuning, test_xbox_retired_console_settings,
		test_xbox_look), program, directory / "xbox" / "cases")
	run_tests(lines, "xbox: ", (test_old_chupathingy_potato,), program, directory / "xbox" / "cases", "xbox")
	return lines


def part_x360(cc, directory):
	lines = []
	program = build(cc, "x360", directory / "x360")
	run_tests(lines, "x360: ", (test_old_chupathingy_potato,), program, directory / "x360" / "cases", "x360")
	return lines


def part_windows64(cc, directory):
	lines = []
	program = build(cc, "windows64", directory / "windows64")
	run_tests(lines, "windows64: ", (test_windows_renderer_default, test_windows_nvidia_renderer), program,
		directory / "windows64" / "cases")
	return lines


def part_steamlink(cc, directory):
	lines = []
	program = build(cc, "steamlink", directory / "steamlink")
	run_tests(lines, "steamlink: ", (test_steamlink_preset,), program, directory / "steamlink" / "cases")
	return lines


ROWS_KINDS = ("desktop", "desktop_glow", "desktop32", "android", "console", "steamlink", "steamdeck")


def part_rows(cc, directory, kind):
	lines = []
	program = build(cc, kind, directory / f"{kind}_rows", rows=True)
	tests = (test_rows_preset_accept, test_rows_page_defaults, test_rows_hdr, test_rows_opensauce,
		test_rows_window, test_rows_frame_rate, test_rows_vsync, test_rows_downloads, test_rows_homes,
		test_rows_all, test_rows_clips, test_rows_title_override, test_value_lists_agree, test_rows_game_list,
		test_steamdeck_rows, test_steamdeck_lcd_rows)
	# (the Steam Deck build: a desktop build's rows, but its own
	# frame rates, which port_settings.py's lists don't have)
	tests = [test for test in tests if not ((kind == "steamdeck" and test in (test_rows_frame_rate, test_value_lists_agree))
		or (kind != "steamdeck" and test in (test_steamdeck_rows, test_steamdeck_lcd_rows)))]
	run_tests(lines, f"{kind}: ", tests, program, directory / f"{kind}_rows" / "cases",
		"desktop" if kind == "steamdeck" else kind)
	return lines


def part_console_limits(cc, directory):
	lines = []
	program = build(cc, "desktop_console_limits", directory / "desktop_console_limits_rows", rows=True)
	run_tests(lines, "desktop_console_limits: ", (test_value_lists_agree,), program,
		directory / "desktop_console_limits_rows" / "cases", "desktop_console_limits")
	return lines


LIGHTING_KINDS = ("desktop", "desktop_glow", "desktop32", "android", "console", "steamlink", "xbox", "x360", "wiiu")


def part_lighting(cc, directory, kind):
	lines = []
	program = build(cc, kind, directory / f"{kind}_lighting")
	run_tests(lines, f"{kind}: ", (test_lighting_older_values, test_retired_values), program,
		directory / f"{kind}_lighting" / "cases", kind)
	run_tests(lines, f"{kind}: ", (test_coop_enemies_default,), program, directory / f"{kind}_lighting" / "cases",
		None, kind)
	return lines


def part_defaults(cc, directory, kind):
	lines = []
	# (OLD_SERVER_FILE, from desktop32's program, for desktop32 and the kinds
	# after it in DEFAULTS, as when the kinds ran one after another)
	global OLD_SERVER_FILE
	kinds = list(DEFAULTS)
	if kinds.index(kind) >= kinds.index("desktop32"):
		old = build(cc, "desktop32", directory / f"{kind}_old_server")
		OLD_SERVER_FILE = make_old_server_file(old, directory / f"{kind}_old_server" / "cases")
	program = build(cc, kind, directory / kind)
	run_tests(lines, f"{kind}: ", (test_unique_settings, test_new_file, test_previous_release_file,
		test_answered_first_question, test_start_alone, test_answered_earlier, test_chosen_port_kept,
		test_file_without_the_settings, test_readded_by_older_version, test_before_config_version,
		test_renamed_setting, test_retired_setting, test_share_profile_retired, test_delta_renamed, test_interrupted_write, test_long_string_write,
		test_layout, test_old_browser_address, test_gearbox_menus_retired, test_menus_engine_xbox_set,
		test_packaged_install, test_server_file, test_follow_file, test_tuning, test_tuning_drawing_knobs,
		test_renderer_round_trip, test_look, test_setting_command, test_preset_from_older_files, test_preset_xbox_and_potato,
		test_preset_environment, test_lighting, test_hdr_row, test_opensauce_effects, test_window_keys,
		test_frame_rate, test_vsync_row, test_playlist_downloads, test_launcher_mode, test_coop_enemies_default,
		test_touch_controls_default, test_audio_spatial),
		program, directory / kind / "cases", DEFAULTS[kind], kind)
	return lines


def main():
	parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
	parser.add_argument("--cc", default=os.environ.get("CC", "cc"))
	parser.add_argument("--jobs", type=int, default=os.cpu_count() or 1,
		help="parts run side by side (default: one for each core; 1: one after another)")
	arguments = parser.parse_args()
	lines = []
	run_tests(lines, "", (test_menus_one_home, test_all_table_keys))
	print("\n".join(lines), flush=True)
	failures = sum(line.startswith("FAIL") for line in lines)
	# (the longest first: the defaults' and the rows' kinds)
	parts = [(part_defaults, kind) for kind in DEFAULTS] + [(part_rows, kind) for kind in ROWS_KINDS] + [
		(part_lighting, kind) for kind in LIGHTING_KINDS] + [(part_xbox,), (part_x360,), (part_windows64,),
		(part_steamlink,), (part_console_limits,)]
	with tempfile.TemporaryDirectory() as directory:
		directory = Path(directory)
		with concurrent.futures.ProcessPoolExecutor(max_workers=max(1, arguments.jobs)) as pool:
			futures = [pool.submit(part, arguments.cc, directory, *rest) for part, *rest in parts]
			for future in futures:
				part_lines = future.result()
				print("\n".join(part_lines), flush=True)
				failures += sum(line.startswith("FAIL") for line in part_lines)
	sys.exit(1 if failures else 0)


if __name__ == "__main__":
	main()
