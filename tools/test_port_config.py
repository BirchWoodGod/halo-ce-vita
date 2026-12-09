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

Needs only a C compiler. Usage: test_port_config.py [--cc clang]
"""

import argparse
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
	},
}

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
}
CHANGED = {
	"desktop": ["display.menus", "display.anti_aliasing", "display.shadow_resolution", "network.tunnel_port", "game.start_with_one_player", "audio.hrtf", "display.player_names", "display.follow_camera", "network.team_change", "audio.resampling", "audio.loudness", "lua.scripts", "display.renderer"],
	"desktop32": ["display.menus", "display.shadow_resolution", "network.tunnel_port", "game.start_with_one_player", "audio.hrtf", "display.player_names", "display.follow_camera", "network.team_change", "audio.resampling", "audio.loudness"],
	"android": ["display.menus", "display.shadow_resolution", "audio.buffer_frames", "network.tunnel_port", "game.start_with_one_player", "audio.hrtf", "display.player_names", "display.follow_camera", "network.team_change", "audio.resampling", "audio.loudness"],
	"server": [],
	"console": ["display.menus", "display.shadow_resolution", "game.start_with_one_player", "display.follow_camera", "network.team_change",
		"audio.resampling", "audio.loudness"],
}
# the changes of the second question (game.defaults_answered = 2), the
# third (3), the fourth (4), the fifth (5) and the latest
# (CONFIG_DEFAULTS_GENERATION): a file answered for an earlier one is asked
# about the later ones only
SECOND = ["network.tunnel_port"]
THIRD = ["game.start_with_one_player"]
FOURTH = ["audio.hrtf"]
FIFTH = ["display.player_names", "display.follow_camera", "network.team_change"]
LATEST = ["audio.resampling", "audio.loudness", "lua.scripts", "display.renderer"]
# (the seventh, the original Xbox's 4:3 picture, is the Xbox's only, which
# asks nothing: test_xbox_follows_new_defaults; the sixth, audio.resampling,
# the eighth, audio.loudness, the tenth, lua.scripts (the builds with Lua's
# only), and the eleventh, bgfx on the 64-bit builds (the ninth went unused),
# are all asked after the fifth; the twelfth, the Steam Link's Performance
# preset, is the Steam Link's only: test_steamlink_preset)
GENERATION = "12"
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


def build(cc, kind, directory):
	"""The test program for a kind of build, in directory."""
	source = directory / "source"
	(source / "SDL3").mkdir(parents=True, exist_ok=True)
	shutil.copy(ROOT / "port/linux/src/port_config.c", source)
	shutil.copy(ROOT / "port/linux/src/port_config.h", source)
	shutil.copy(ROOT / "port/linux/src/packaged_install.h", source)
	shutil.copy(ROOT / "port/linux/src/config_template_repair.h", source)
	shutil.copy(ROOT / "port/linux/include/halo_port_limits.h", source)
	shutil.copy(ROOT / "port/linux/include/halo_port_capacity.h", source)
	shutil.copy(ROOT / "port/linux/include/halo_port_features.h", source)
	shutil.copy(ROOT / "port/linux/include/halo_console_memory.h", source)
	shutil.copy(ROOT / "port/linux/include/halo_console_features.h", source)
	(source / "platform.h").write_text(STUB_PLATFORM)
	(source / "posix.h").write_text(STUB_POSIX)
	(source / "SDL3/SDL.h").write_text(STUB_SDL)
	program = directory / f"port_config_test_{kind}"
	subprocess.run([cc, "-std=c11", "-D_DEFAULT_SOURCE", "-D_DARWIN_C_SOURCE", "-Wall", "-Werror", "-g",
		"-DHALO_PORT_CONFIG_TEST", *DEFINES[kind], "-I", str(source), "-I", str(ROOT / "port/third_party/tomlc17"),
		str(source / "port_config.c"), str(ROOT / "tools/tests/port_config_test.c"),
		str(ROOT / "port/third_party/tomlc17/tomlc17.c"), "-lpthread", "-o", str(program)],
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


def previous_release_file(case, kind):
	"""A file as the previous release wrote it: every setting commented out,
	at that release's defaults."""
	text = fresh_file(case, kind)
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
		check("Sharper shadows" not in output and "menus" not in output and "A fixed port" not in output and
			"Start a game you host alone" not in output,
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
		text = fresh_file(case, kind)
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
			lines, commented = value_lines(text, "interpolation")
			check(not lines and len(commented) == 1, f"readded/new: interpolation: {lines} {commented}")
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
	text = fresh_file(case, kind)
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
		check(float(values["display.loading_screen_multiplayer_seconds"]) == 0.0,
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
	alone, are never told."""
	case = Case(program, directory / "menus_retired")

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
	old = re.sub(r"^# interpolation = .*$", "interpolation = false", old, count=1, flags=re.M)
	case.path.write_text(old)
	values, output = case.get("display.interpolation", "audio.volume", "network.tunnel_port")
	check(values["display.interpolation"] == "false" and float(values["audio.volume"]) == 0.5 and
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
		and "aniso=" not in lines[1], f"tuning/potato: {lines[1]!r}")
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
	check({"shadows", "doors_block_light", "scoreboard_panel"} <= set(look_knobs(lines[0])), f"look: {lines[0]}")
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
		knobs["doors_block_light"] == ("true", "(hand)") and knobs["scoreboard_panel"] == ("false", "(look)"),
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
			check(values[name] == wanted, f"preset/xbox_potato: {name} is {values[name]}, not {wanted} ({values})")
		check(values["display.preset"] == "performance", f"preset/xbox_potato: {values}")
		_, output = case.run("preset")
		check("preset_shown=custom" in output, f"preset/xbox_potato: shown {output}")
		text = case.text()
		check(re.search(r"^doors_block_light = (true|false)$", text, re.M) and
			re.search(r'^hud_safe_zone = "xbox"$', text, re.M), f"preset/xbox_potato: not written as the player's")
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
	kept = [name for name in names if name not in sets]
	check("display.scoreboard_background" in kept, f"{kind}/chupathingy_potato: {kept}")
	for name in kept:
		check(values[name] == chupathingy[name],
			f"{kind}/chupathingy_potato: {name} is {values[name]}, not {chupathingy[name]} ({values})")
	_, output = case.run("preset")
	check("preset_shown=custom" in output, f"{kind}/chupathingy_potato: shown {output}")
	text = case.text()
	check(re.search(r"^scoreboard_background = true$", text, re.M), f"{kind}/chupathingy_potato: not written as the player's")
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
		check(re.search(r"^defaults_answered = 12$", text, re.M), f"steamlink/{answer}: the answer is not written")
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
			"tuning.shadow_pixels": "120", "tuning.object_cull_pixels": "8", "tuning.present_mode": "adaptive"},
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


def main():
	parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
	parser.add_argument("--cc", default=os.environ.get("CC", "cc"))
	arguments = parser.parse_args()
	failures = 0
	with tempfile.TemporaryDirectory() as directory:
		directory = Path(directory)
		program = build(arguments.cc, "xbox", directory / "xbox")
		for test in (test_xbox_follows_new_defaults, test_xbox_tuning, test_xbox_retired_console_settings, test_xbox_look):
			try:
				test(program, directory / "xbox" / "cases")
				print(f"ok   xbox: {test.__name__}")
			except AssertionError as error:
				print(f"FAIL xbox: {test.__name__}: {error}")
				failures += 1
		for kind in ("xbox", "x360"):
			if kind != "xbox":
				program = build(arguments.cc, kind, directory / kind)
			try:
				test_old_chupathingy_potato(program, directory / kind / "cases", kind)
				print(f"ok   {kind}: test_old_chupathingy_potato")
			except AssertionError as error:
				print(f"FAIL {kind}: test_old_chupathingy_potato: {error}")
				failures += 1
		program = build(arguments.cc, "steamlink", directory / "steamlink")
		try:
			test_steamlink_preset(program, directory / "steamlink" / "cases")
			print("ok   steamlink: test_steamlink_preset")
		except AssertionError as error:
			print(f"FAIL steamlink: test_steamlink_preset: {error}")
			failures += 1
		for kind in DEFAULTS:
			program = build(arguments.cc, kind, directory / kind)
			if kind == "desktop32":
				global OLD_SERVER_FILE
				OLD_SERVER_FILE = make_old_server_file(program, directory / kind / "cases")
			for test in (test_unique_settings, test_new_file, test_previous_release_file, test_answered_first_question,
				test_start_alone, test_answered_earlier, test_chosen_port_kept, test_file_without_the_settings,
				test_readded_by_older_version, test_before_config_version, test_renamed_setting,
				test_retired_setting, test_delta_renamed, test_interrupted_write, test_long_string_write, test_layout, test_old_browser_address, test_gearbox_menus_retired, test_packaged_install,
				test_server_file, test_follow_file, test_tuning, test_tuning_drawing_knobs, test_renderer_round_trip, test_look,
				test_preset_from_older_files, test_preset_xbox_and_potato, test_preset_environment):
				try:
					test(program, directory / kind / "cases", DEFAULTS[kind], kind)
					print(f"ok   {kind}: {test.__name__}")
				except AssertionError as error:
					print(f"FAIL {kind}: {test.__name__}: {error}")
					failures += 1
	sys.exit(1 if failures else 0)


if __name__ == "__main__":
	main()
