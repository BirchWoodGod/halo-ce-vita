"""Check the limits on Chimera Lua scripts (port/linux/game/lua_scripting.c).

Plays a level twice with scripts of its own in an isolated data folder (no
network, its own save root and home):

- a script that never returns as it loads, and one whose tick callback never
  returns, are stopped and closed, and the game plays on to its last tick
  (a map's own script comes with a download: it must never hang the game);
- with debug.lua_sandbox_all, which gives every script a map's own scripts'
  sandbox: package, io, require and load are not there, and
  execute_script("crash") and core_save are refused and logged, the game
  playing on;
- execute_chimera_command does the commands the game has (fov, af, mouse
  sensitivity, show_fps), accepts the ones it has nothing for and refuses
  and logs the rest;
- an Xbox map's tag index works for get_tag and spawn_object;
- Lua 5.1 / LuaJIT idioms (bit, bit32, getfenv, setfenv, math.pow, unpack, loadstring) work, and
  get_tag takes a tag group by name;
- tick_rate sets the game's speed, except for a map's own script;
- what a script prints has every address but loopback written as a tag.

Usage: python3 tools/test_lua_sandbox.py --binary <game> --maps <Xbox maps>
(the game: build/linux64/chupathingy, or the Mac app's
Contents/MacOS/chupathingy).

Or on the 64-bit Android app: python3 tools/test_lua_sandbox.py --adb
<device serial>, with the app installed on a test emulator whose data folder
has the Xbox maps already, and adb as root there (adb root: an emulator
image without the Play Store), since the app's log is the app's alone. The scripts go in its data folder's
lua/scripts/global, debug.lua_sandbox_all in its config.toml for the second
run, and each run plays for a while and is stopped; the game's ticks aren't
counted there (the determinism recorder takes its settings from the
environment, which the app has none of), "alive 200" shows it played on.
The data folder's init.txt, scripts and config.toml are put back after.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time

TICKS = 240
TIME_LIMIT = 300

LOOPS = {
    "loop_load.lua": "clua_version = 2.056\nwhile true do end\n",
    "loop_tick.lua": (
        "clua_version = 2.056\n"
        "local n = 0\n"
        "function OnTick()\n"
        "  n = n + 1\n"
        "  if n == 30 then while true do pcall(function() while true do end end) end end\n"
        "end\n"
        "set_callback('tick', 'OnTick')\n"
    ),
    "loop_budget.lua": (
        "clua_version = 2.056\n"
        "local n = 0\n"
        "function OnTick()\n"
        "  n = n + 1\n"
        "  if n >= 20 then local t = os.clock() while os.clock() - t < 0.015 do end end\n"
        "end\n"
        "set_callback('tick', 'OnTick')\n"
        "set_callback('frame', 'OnTick')\n"
    ),
    "gc.lua": (
        "clua_version = 2.056\n"
        "local ok, e = pcall(setmetatable, {}, {__gc = function() while true do end end})\n"
        "console_out('gc: setmetatable ' .. tostring(ok))\n"
        "local mt = {}\n"
        "local kept = setmetatable({}, mt)\n"
        "mt.__gc = function() while true do end end\n"
        "kept = nil\n"
        "collectgarbage()\n"
        "collectgarbage()\n"
        "console_out('gc: collected')\n"
        "console_out('gc: later ' .. tostring(pcall(setmetatable, {}, mt)))\n"
        "local f = io.open('gc.txt', 'w')\n"
        "console_out('gc: file metatable ' .. tostring(getmetatable(f)))\n"
        "f:close()\n"
    ),
    "pattern.lua": (
        "clua_version = 2.056\n"
        "local t = os.clock()\n"
        "local ok, e = pcall(string.find, string.rep('a', 3000), '.-.-.-.-b')\n"
        "console_out(string.format('pattern: %s %s %.1f', tostring(ok), tostring(e), os.clock() - t))\n"
        "ok = pcall(function() for _ in string.gmatch(string.rep('a', 3000), '.-.-.-.-b') do end end)\n"
        "console_out('pattern: gmatch ' .. tostring(ok))\n"
        "ok = pcall(string.gsub, string.rep('a', 3000), '.-.-.-.-b', 'x')\n"
        "console_out('pattern: gsub ' .. tostring(ok))\n"
        "console_out('pattern: plain ' .. tostring(string.find('hello world', 'o w')))\n"
    ),
    "quota.lua": (
        "clua_version = 2.056\n"
        "local deep = string.rep('d/', 20) .. 'x.txt'\n"
        "console_out('quota: deep ' .. tostring(io.open(deep, 'w')))\n"
        "console_out('quota: shallow ' .. tostring(io.open('a/b/ok.txt', 'w') ~= nil))\n"
        "console_out('quota: names ' .. tostring(io.open('nul', 'w')) .. ' ' .. tostring(io.open('a/COM1.txt', 'w')) ..\n"
        "  ' ' .. tostring(io.open('Aux.log', 'r')) .. ' ' .. tostring(io.open('trail. ', 'w')) .. ' ' ..\n"
        "  tostring(io.open('console.txt', 'w') ~= nil))\n"
    ),
    "c_loops.lua": (
        "clua_version = 2.056\n"
        "console_out('c_loops: move ' .. tostring(pcall(table.move, {}, 1, math.maxinteger - 1, 1, {})))\n"
        "console_out('c_loops: rep ' .. tostring(string.rep('', 1e18, '') == ''))\n"
        "local big = setmetatable({}, {__len = function() return 1 << 40 end})\n"
        "console_out('c_loops: insert ' .. tostring(pcall(table.insert, big, 1, 'x')))\n"
        "console_out('c_loops: remove ' .. tostring(pcall(table.remove, big, 1)))\n"
        "console_out('c_loops: sort ' .. tostring(pcall(table.sort, big)))\n"
    ),
    "z_alive.lua": (
        "clua_version = 2.056\n"
        "local n = 0\n"
        "function OnTick() n = n + 1; if n == 200 then console_out('alive 200') end end\n"
        "set_callback('tick', 'OnTick')\n"
    ),
}

SHIMS = {
    "shims.lua": (
        "clua_version = 2.056\n"
        "local n = 0\n"
        "function OnTick()\n"
        "  n = n + 1\n"
        "  if n ~= 3 then return end\n"
        "  console_out('shim: bit ' .. table.concat({bit.band(0xFF00, 0x0FF0), bit.bor(1, 2, 4), bit.bxor(5, 3),\n"
        "    bit.lshift(1, 31), bit.rshift(-1, 28), bit.arshift(-16, 2), bit.bnot(0), bit.tobit(0xFFFFFFFF),\n"
        "    bit.rol(0x80000001, 1), bit.ror(1, 1), bit.bswap(0x12345678), bit.band(3.0, 1), bit.band(-1, 0xFF)}, ','))\n"
        "  console_out('shim: hex ' .. bit.tohex(255) .. ',' .. bit.tohex(255, -2) .. ',' .. bit.tohex(-1, 4))\n"
        "  console_out('shim: math ' .. math.pow(2, 10) .. ',' .. math.log10(1000) .. ',' .. math.floor(math.atan2(1, 1) * 4 + 0.5))\n"
        "  console_out('shim: unpack ' .. select('#', unpack({1, 2, 3})) .. ' getn ' .. table.getn({1, 2, 3}))\n"
        "  console_out('shim: loadstring ' .. tostring(loadstring('return 7')()) .. ' ' .. tostring(loadstring('x =')))\n"
        "  console_out('shim: bytecode ' .. tostring(loadstring('\\27Lua')))\n"
        "  local function inner() return fenv_value end\n"
        "  local same = setfenv(inner, {fenv_value = 42}) == inner\n"
        "  console_out('shim: fenv ' .. tostring(same) .. ' ' .. tostring(inner()) .. ' ' .. tostring(getfenv(inner).fenv_value) ..\n"
        "    ' ' .. tostring(getfenv(0) == _G) .. ' ' .. tostring(getfenv(print) == _G) .. ' ' .. tostring(fenv_value) ..\n"
        "    ' ' .. tostring(pcall(setfenv, print, {})))\n"
        "  console_out('shim: bit32 ' .. table.concat({bit32.band(0xFFFFFFFF, 0xFF), bit32.lshift(1, 31), bit32.rshift(0x80000000, 31),\n"
        "    bit32.arshift(0x80000000, 31), bit32.extract(0xF0, 4, 4), bit32.replace(0, 0xF, 4, 4), bit32.lrotate(0x80000000, 1),\n"
        "    bit32.bnot(0), bit32.lshift(1, 32), tostring(bit32.btest(1, 2))}, ','))\n"
        "  console_out('shim: group ' .. tostring(get_tag('weapon', 'weapons/pistol/pistol')) .. ' ' ..\n"
        "    tostring(get_tag('not_a_group', 'x')))\n"
        "  set_callback('tick', '')\n"
        "end\n"
        "set_callback('tick', 'OnTick')\n"
    ),
}

SANDBOX = {
    "sandbox.lua": (
        "clua_version = 2.056\n"
        "console_out('sandbox: package ' .. type(package) .. ' io ' .. type(io) .. ' require ' .. type(require)\n"
        "  .. ' load ' .. type(load) .. ' sandboxed ' .. tostring(sandboxed))\n"
        "console_out('sandbox: shims ' .. type(bit) .. ' ' .. type(loadstring) .. ' ' .. type(unpack) .. ' ' .. type(bit32) .. ' ' .. type(getfenv) .. ' ' .. type(setfenv))\n"
        "function OnTick()\n"
        "  console_out('sandbox: tick_rate ' .. tick_rate(60))\n"
        "  execute_script('crash')\n"
        "  execute_script('(begin (core_save))')\n"
        "  execute_script('(set game_speed 5)')\n"
        "  execute_script('(begin (map_reset))')\n"
        "  execute_script('(begin ;* x *; (crash))')\n"
        "  execute_script('(begin ; x\\n (quit))')\n"
        "  execute_script('(begin (debug_memory_by_file))')\n"
        "  console_out('sandbox: after crash')\n"
        "  console_out('addresses 8.8.8.8:2302 192.168.1.5 [2001:db8::1]:2302 127.0.0.1:2302 ::1 12:30:45')\n"
        "  console_out('more IP:8.8.4.4 player_1.1.1.1 2001:db8::2. ::ffff:9.9.9.9 end')\n"
        "  set_callback('tick', '')\n"
        "end\n"
        "set_callback('tick', 'OnTick')\n"
    ),
}



def script_lists():
    """the names the game keeps from a map's scripts, read from its source:
    (what no map may call, what no map may set), and the same two for a
    downloaded map"""
    source = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "source", "hs")

    def names(file_name, list_name):
        with open(os.path.join(source, file_name)) as file:
            text = file.read()
        body = re.search(r"static char const \*const " + list_name + r"\[\]\s*=\s*\{(.*?)\};", text, re.S).group(1)
        body = re.sub(r"/\*.*?\*/", "", body, flags=re.S)
        return re.findall(r'"([^"]+)"', body)

    functions = [name for name in names("hs.c", "hs_functions_denied_to_maps") if name != "cond"]
    return (functions, names("hs_globals_external.c", "hs_external_globals_denied_to_maps"),
        names("hs.c", "hs_functions_denied_to_downloaded_maps"), names("hs.c", "hs_globals_denied_to_downloaded_maps"))


def script_refused(log, name):
    """whether the log has the name refused: by itself, or (logged once for
    them all) another name with the same first part, for the first parts a
    sandboxed script is refused by (lua_scripting.c's core_, sv_ and such)"""
    if f"execute_script: {name} is not allowed" in log:
        return True
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "port", "linux", "game", "lua_scripting.c")) as file:
        body = re.search(r"lua_sandbox_refused_names\[\]\s*=\s*\{(.*?)\};", file.read(), re.S).group(1)
    firsts = [first for first in re.findall(r'"([^"]+)"', body) if first.endswith("_") and name.startswith(first)]
    return any(re.search(r"execute_script: " + re.escape(first) + r"\w* is not allowed", log) for first in firsts)


def script_lists_script(functions, global_names):
    """a script that names each in execute_script"""
    lines = ["clua_version = 2.056", "function OnTick()"]
    for name in functions:
        lines.append(f"  execute_script('(begin ({name}))')")
    for name in global_names:
        lines.append(f"  execute_script('(set {name} 0)')")
    lines += ["  execute_script('(cond (true (print 1)))')", "  console_out('lists: done')",
        "  set_callback('tick', '')", "end", "set_callback('tick', 'OnTick')", ""]
    return {"lists.lua": "\n".join(lines)}


# (an Xbox map's tag index: a tag's group, id and path and spawn_object work; its
# tag data, laid out as the Xbox has it, is not read)
TAGS = {
    "tags.lua": (
        "clua_version = 2.056\n"
        "local n = 0\n"
        "function OnTick()\n"
        "  n = n + 1\n"
        "  if n ~= 60 then return end\n"
        "  local pistol = get_tag('weap', 'weapons\\\\pistol\\\\pistol')\n"
        "  local scenario = get_tag('scnr', 'levels\\\\b30\\\\b30')\n"
        "  console_out('tags: found ' .. tostring(pistol ~= nil) .. ' ' .. tostring(scenario ~= nil) .. ' ' ..\n"
        "    tostring(get_tag('weap', 'weapons\\\\no\\\\such')))\n"
        "  local id = read_dword(pistol + 0xC)\n"
        "  console_out('tags: group ' .. string.format('%08x', read_dword(pistol)) .. ' path ' ..\n"
        "    read_string(read_dword(pistol + 0x10)) .. ' by id ' .. tostring(get_tag(id) == pistol))\n"
        "  local object = spawn_object('weap', 'weapons\\\\pistol\\\\pistol', 0, 0, 0)\n"
        "  console_out('tags: spawned ' .. tostring(object ~= nil and object ~= 0xFFFFFFFF))\n"
        "  console_out('tags: data ' .. read_dword(read_dword(pistol + 0x14)))\n"
        "  set_callback('tick', '')\n"
        "end\n"
        "set_callback('tick', 'OnTick')\n"
    ),
}

# (what a script may write in an object and a player: a map's own script
# plain values alone, the other scripts all of it. Each write is of the
# value there plus one, read back, then put back as it was)
WRITES = {
    "writes.lua": (
        "clua_version = 2.056\n"
        "local n = 0\n"
        "local function took(address, read, write)\n"
        "  local was = read(address)\n"
        "  write(address, was + 1)\n"
        "  local now = read(address)\n"
        "  write(address, was)\n"
        "  return tostring(now ~= was)\n"
        "end\n"
        "function OnTick()\n"
        "  n = n + 1\n"
        "  local object, player = get_dynamic_player(), get_player()\n"
        "  if n < 60 or not object or not player then return end\n"
        "  console_out('writes: position ' .. took(object + 0x5C, read_float, write_float) ..\n"
        "    ' vitality ' .. took(object + 0xE0, read_float, write_float) ..\n"
        "    ' speed ' .. took(player + 0x6C, read_float, write_float))\n"
        "  console_out('writes: name ' .. took(player + 0x1A, read_word, write_word))\n"
        "  if sandboxed then\n"
        "    console_out('writes: definition ' .. took(object, read_dword, write_dword) ..\n"
        "      ' type ' .. took(object + 0xB4, read_word, write_word) ..\n"
        "      ' unit ' .. took(player + 0x34, read_dword, write_dword))\n"
        "  end\n"
        "  set_callback('tick', '')\n"
        "end\n"
        "set_callback('tick', 'OnTick')\n"
    ),
}

# (the tick rate a script sets: the game's speed)
TICKRATE = {
    "tickrate.lua": (
        "clua_version = 2.056\n"
        "local n = 0\n"
        "function Never() end\n"
        "set_callback('map preload', 'Never')\n"
        "set_callback('spawn', 'Never')\n"
        "set_callback('prespawn', 'Never')\n"
        "function OnTick()\n"
        "  n = n + 1\n"
        "  if n ~= 3 then return end\n"
        "  console_out('tickrate: before ' .. tick_rate())\n"
        "  console_out('tickrate: set ' .. tick_rate(60))\n"
        "  console_out('tickrate: small ' .. tostring(pcall(tick_rate, 0.001)))\n"
        "  console_out('tickrate: back ' .. tick_rate(30))\n"
        "  set_callback('tick', '')\n"
        "end\n"
        "set_callback('tick', 'OnTick')\n"
    ),
}

# (the Chimera commands a script runs)
COMMANDS = {
    "commands.lua": (
        "clua_version = 2.056\n"
        "local n = 0\n"
        "function OnTick()\n"
        "  n = n + 1\n"
        "  if n ~= 3 then return end\n"
        "  execute_chimera_command('chimera_fov 200', false)\n"
        "  execute_chimera_command('chimera_fov abc', false)\n"
        "  execute_chimera_command('chimera_af true', false)\n"
        "  execute_chimera_command('chimera_mouse_sensitivity 2', true)\n"
        "  execute_chimera_command('chimera_show_fps true', false)\n"
        "  execute_chimera_command('chimera_budget 1', false)\n"
        "  execute_chimera_command('chimera_block_zoom_blur true', false)\n"
        "  execute_chimera_command('chimera_devmode true', false)\n"
        "  execute_chimera_command('chimera_fov_extra 90', false)\n"
        "  console_out('commands: unknown ' .. tostring(pcall(execute_chimera_command, 'chimera_nonsense 1', false)))\n"
        "  set_callback('tick', '')\n"
        "end\n"
        "set_callback('tick', 'OnTick')\n"
    ),
}


def play(binary, maps, work, name, scripts, extra):
    folder = os.path.join(work, name)
    shutil.rmtree(folder, ignore_errors=True)
    for sub in ("home", "saves", "data/lua/scripts/global"):
        os.makedirs(os.path.join(folder, sub))
    os.symlink(os.path.abspath(maps), os.path.join(folder, "data", "maps"))
    for file_name, text in scripts.items():
        with open(os.path.join(folder, "data", "lua", "scripts", "global", file_name), "w") as script:
            script.write(text)
    with open(os.path.join(folder, "data", "init.txt"), "w") as init:
        init.write("map_name b30\n")
    hashes = os.path.join(folder, "hashes.txt")
    env = {
        "PATH": os.environ.get("PATH", "/usr/bin:/bin"),
        "HOME": os.path.join(folder, "home"),
        "HALO_DATA_ROOT": os.path.join(folder, "data"),
        "HALO_SAVE_ROOT": os.path.join(folder, "saves"),
        "HALO_UPDATE_AUTO": "false",
        "HALO_DISCORD_APPLICATION": "",
        "HALO_CRASH_REPORTS": "no",
        "HALO_NET_ONLINE": "false",
        "HALO_NET_LIST_GAMES": "false",
        "HALO_NET_REPORT_GAMES": "false",
        "HALO_NET_BROWSER": "",
        "HALO_NET_JOIN_FROM_CLIPBOARD": "false",
        "HALO_NET_ALLOW_UPNP": "false",
        "HALO_NET_MAPS_URL": "",
        "HALO_DEDICATED_PUBLIC": "false",
        "SDL_VIDEO_DRIVER": "dummy",
        "SDL_AUDIO_DRIVER": "dummy",
        "HALO_LUA_SCRIPTS": "true",
        "HALO_DETERMINISM": "record:" + os.path.join(folder, "inputs.bin"),
        "HALO_DETERMINISM_HASHES": hashes,
        "HALO_DETERMINISM_TICKS": str(TICKS),
    }
    if "LD_LIBRARY_PATH" in os.environ:
        env["LD_LIBRARY_PATH"] = os.environ["LD_LIBRARY_PATH"]
    env.update(extra)
    with open(os.path.join(folder, "out.log"), "wb") as output:
        subprocess.run([os.path.abspath(binary)], cwd=os.path.join(folder, "data"), env=env, stdout=output,
            stderr=subprocess.STDOUT, timeout=TIME_LIMIT)
    with open(os.path.join(folder, "saves", "logs", "debug.txt"), errors="replace") as debug:
        log = debug.read()
    ticks = 0
    if os.path.exists(hashes):
        with open(hashes) as lines:
            ticks = sum(1 for line in lines if not line.startswith("#"))
    return log, ticks


ANDROID_PACKAGE = "dev.horrible.chupathingyce"
ANDROID_DATA = f"/sdcard/Android/data/{ANDROID_PACKAGE}/files"
# (how long a run on the phone plays: past the 200th tick of the level, with
# the menus and the level's load before it on a slow emulator)
ANDROID_SECONDS = 300


class Android:
    """the app on a test device or emulator, by its serial (adb -s)"""

    def __init__(self, serial, work):
        self.serial = serial
        self.work = work
        self.saved = os.path.join(work, "saved")
        os.makedirs(self.saved, exist_ok=True)

    def adb(self, *arguments, check=True):
        # (an emulator's connection drops now and then: each command, which
        # does the same again, is tried again)
        for attempt in range(4):
            result = subprocess.run(["adb", "-s", self.serial, *arguments], capture_output=True, text=True,
                timeout=600)
            if result.returncode == 0:
                break
            time.sleep(3)
        if check and result.returncode != 0:
            raise subprocess.CalledProcessError(result.returncode, result.args, result.stdout, result.stderr)
        return result

    def shell(self, command, check=True):
        return self.adb("shell", command, check=check)

    def own(self, path):
        """what was pushed as root, given to the app (the data folder's owner)"""
        self.shell(f"chown -R $(stat -c %u {ANDROID_DATA}):$(stat -c %g {ANDROID_DATA}) {path}", check=False)

    def keep(self):
        """the data folder's own init.txt, config.toml and global scripts, to put back"""
        for name in ("init.txt", "config.toml"):
            self.adb("pull", f"{ANDROID_DATA}/{name}", os.path.join(self.saved, name), check=False)
        self.shell(f"rm -rf {ANDROID_DATA}/lua-sandbox-kept && if [ -d {ANDROID_DATA}/lua/scripts/global ]; then "
                   f"mv {ANDROID_DATA}/lua/scripts/global {ANDROID_DATA}/lua-sandbox-kept; fi", check=False)

    def restore(self):
        self.shell(f"rm -rf {ANDROID_DATA}/lua/scripts/global {ANDROID_DATA}/init.txt", check=False)
        self.shell(f"if [ -d {ANDROID_DATA}/lua-sandbox-kept ]; then "
                   f"mv {ANDROID_DATA}/lua-sandbox-kept {ANDROID_DATA}/lua/scripts/global; fi", check=False)
        for name in ("init.txt", "config.toml"):
            path = os.path.join(self.saved, name)
            if os.path.exists(path):
                self.adb("push", path, f"{ANDROID_DATA}/{name}", check=False)
                self.own(f"{ANDROID_DATA}/{name}")

    def play(self, name, scripts, sandbox_all):
        folder = os.path.join(self.work, name)
        shutil.rmtree(folder, ignore_errors=True)
        os.makedirs(os.path.join(folder, "global"))
        for file_name, text in scripts.items():
            with open(os.path.join(folder, "global", file_name), "w") as script:
                script.write(text)
        with open(os.path.join(folder, "init.txt"), "w") as init:
            init.write("map_name b30\n")
        self.shell(f"am force-stop {ANDROID_PACKAGE}", check=False)
        self.shell(f"rm -rf {ANDROID_DATA}/lua/scripts/global")
        self.shell(f"mkdir -p {ANDROID_DATA}/lua/scripts")
        self.adb("push", os.path.join(folder, "global"), f"{ANDROID_DATA}/lua/scripts/")
        self.adb("push", os.path.join(folder, "init.txt"), f"{ANDROID_DATA}/init.txt")
        self.own(f"{ANDROID_DATA}/lua {ANDROID_DATA}/init.txt")
        # (debug.lua_sandbox_all in config.toml, where a new file has it
        # commented out at its default; the app has no environment)
        config = os.path.join(self.saved, "config.toml")
        if os.path.exists(config):
            with open(config) as source:
                text = source.read()
            text = re.sub(r"^#? ?lua_sandbox_all = (true|false)$", f"lua_sandbox_all = {'true' if sandbox_all else 'false'}",
                text, flags=re.M)
            with open(os.path.join(folder, "config.toml"), "w") as target:
                target.write(text)
            self.adb("push", os.path.join(folder, "config.toml"), f"{ANDROID_DATA}/config.toml")
            self.own(f"{ANDROID_DATA}/config.toml")
        self.shell(f"rm -f {ANDROID_DATA}/logs/debug.txt", check=False)
        # (a run stopped as these are leaves bgfx's start marked as one that
        # closed early, and the next start would fall back to OpenGL ES and
        # ask about it: port/linux/src/d3d8_bgfx.inl)
        self.shell(f"rm -f {ANDROID_DATA}/save/bgfx-*.starting {ANDROID_DATA}/save/bgfx-failed.txt", check=False)
        self.shell(f"am start -n {ANDROID_PACKAGE}/com.halo.decomp.LauncherActivity")
        time.sleep(ANDROID_SECONDS)
        self.shell(f"am force-stop {ANDROID_PACKAGE}", check=False)
        log_path = os.path.join(folder, "debug.txt")
        self.adb("pull", f"{ANDROID_DATA}/logs/debug.txt", log_path, check=False)
        log = ""
        if os.path.exists(log_path):
            with open(log_path, errors="replace") as debug:
                log = debug.read()
        return log, TICKS


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--binary")
    parser.add_argument("--maps")
    parser.add_argument("--adb", metavar="SERIAL", help="the 64-bit Android app on this test device or emulator")
    parser.add_argument("--work", help="folder for the runs (default: a temporary one)")
    arguments = parser.parse_args()
    if not arguments.adb and not (arguments.binary and arguments.maps):
        parser.error("--binary and --maps, or --adb")
    work = arguments.work or tempfile.mkdtemp(prefix="lua-sandbox-")
    failures = []
    android = Android(arguments.adb, work) if arguments.adb else None

    def run(name, scripts, extra):
        if android:
            return android.play(name, scripts, bool(extra))
        return play(arguments.binary, arguments.maps, work, name, scripts, extra)

    def check(condition, what):
        print(("ok   " if condition else "FAIL ") + what)
        if not condition:
            failures.append(what)

    if android:
        android.keep()
    try:
        failed = check_all(run, check)
    finally:
        if android:
            android.restore()
    if failed:
        print(f"{len(failures)} failed (runs in {work})")
        sys.exit(1)
    if not arguments.work:
        shutil.rmtree(work, ignore_errors=True)
    print("all passed")


def check_all(run, report):
    """the runs and their checks (each told to report); True if any failed"""
    failed = []

    def check(condition, what):
        report(condition, what)
        if not condition:
            failed.append(what)

    log, ticks = run("loops", LOOPS, {})
    check(ticks == TICKS, f"loops: the game played all {TICKS} ticks ({ticks})")
    check("loop_load.lua: ran for more than 5000 ms at once: stopped" in log, "loops: a script that never loads is stopped")
    check("loop_tick.lua: used more than 20 ms in a tick: stopped" in log or
        "loop_tick.lua: ran for more than 1000 ms at once: stopped" in log, "loops: a tick callback that never returns is stopped")
    check("loop_budget.lua: used more than 20 ms in a tick: stopped" in log,
        "loops: a script that takes 15 ms a call, several calls a tick, is stopped by the tick's budget")
    check("c_loops: move false" in log and "c_loops: rep true" in log and "c_loops: insert false" in log and
        "c_loops: sort false" in log and "c_loops: remove false" in log,
        "c loops: table.move, insert, remove and sort past 2^24 refused; rep of empty is quick")
    check("gc: setmetatable false" in log, "gc: a metatable with __gc is refused")
    check("gc: collected" in log, "gc: a __gc added later is never called")
    check("gc: later false" in log, "gc: nor is that metatable taken again")
    check("gc: file metatable false" in log, "gc: an open file's metatable is not given out")
    line = next((line for line in log.splitlines() if "console: pattern: false" in line), "")
    check("pattern takes too long" in line and float(line.rsplit(" ", 1)[-1]) < 5, f"pattern: find stops: {line}")
    check("pattern: gmatch false" in log and "pattern: gsub false" in log, "pattern: gmatch and gsub stop")
    check("pattern: plain 5" in log, "pattern: plain patterns work")
    check("quota: deep nil" in log and "quota: shallow true" in log, "quota: a path too deep is refused")
    check("quota: names nil nil nil nil true" in log and "has a name a file cannot have on every system" in log,
        "quota: a Windows device's name, or one ending in a dot or a space, is refused; console.txt is a file")
    check("loop_tick.lua: closed" in log, "loops: the stopped script is closed")
    check("alive 200" in log, "loops: the other scripts run on")

    log, ticks = run("commands", COMMANDS, {})
    check(ticks == TICKS, f"commands: the game played all {TICKS} ticks ({ticks})")
    check("chimera_fov 120.000 (display.field_of_view, for this run)" in log, "commands: chimera_fov sets the field of view, kept to 50-120")
    check("chimera_fov refused: it takes a number" in log, "commands: a number that is none is refused and logged")
    check("chimera_af on (display.anisotropic_filtering, for this run)" in log, "commands: chimera_af sets anisotropic filtering")
    check("chimera_mouse_sensitivity 2.000 (input.mouse_sensitivity, for this run)" in log, "commands: chimera_mouse_sensitivity")
    check("chimera_show_fps on" in log, "commands: chimera_show_fps")
    check("chimera_budget accepted" in log and "chimera_block_zoom_blur accepted" in log, "commands: the ones the game has nothing for are accepted and logged")
    check("chimera_devmode refused: developer mode is not for a script" in log, "commands: chimera_devmode is refused and logged")
    check("chimera_fov refused: not a command the game takes" in log, "commands: a longer name than a command's is refused")
    check("not a command the game takes" in log and "commands: unknown false" in log, "commands: an unknown command is an error and is logged")

    log, ticks = run("shims", SHIMS, {})
    check(ticks == TICKS, f"shims: the game played all {TICKS} ticks ({ticks})")
    check("shim: bit 3840,7,6,-2147483648,15,-4,-1,-1,3,-2147483648,2018915346,1,255" in log, "shims: bit.band/bor/bxor/shifts/rotates/bswap as LuaJIT's, 32-bit signed")
    check("shim: hex 000000ff,FF,ffff" in log, "shims: bit.tohex")
    check("shim: math 1024.0,3.0,3" in log, "shims: math.pow, log10, atan2")
    check("shim: unpack 3 getn 3" in log, "shims: unpack and table.getn")
    check("shim: loadstring 7 nil" in log, "shims: loadstring runs text and gives nil for bad text")
    check("shim: fenv true 42 42 true true nil false" in log, "shims: setfenv gives a function an environment of its own, getfenv reads it")
    check("shim: bit32 255,2147483648,1,4294967295,15,240,1,4294967295,0,false" in log, "shims: bit32 as Lua 5.2's, unsigned")
    check("shim: bytecode nil" in log, "shims: loadstring refuses bytecode")
    check("shim: group nil nil" in log and "not_a_group is not a tag group" in log and "weapon is not a tag group" not in log,
        "shims: get_tag takes a group by name; a name that is no group is logged")

    log, ticks = run("tickrate", TICKRATE, {})
    check(ticks == TICKS, f"tickrate: the game played all {TICKS} ticks ({ticks})")
    check("tickrate: before 30.0" in log and "tickrate: set 60.0" in log and "tickrate: back 30.0" in log,
        "tickrate: tick_rate reads the game's rate and sets it (the game's speed)")
    check(all(f'the "{name}" callback is never called (nor by Chimera)' in log for name in ("map preload", "spawn", "prespawn")),
        "tickrate: map preload, spawn and prespawn are taken and logged, never called (Chimera never calls them)")
    check("tickrate: small false" in log, "tickrate: a rate under 0.01 is an error")

    log, ticks = run("sandbox", SANDBOX, {"HALO_LUA_SANDBOX_ALL": "1"})
    check(ticks == TICKS, f"sandbox: the game played all {TICKS} ticks ({ticks})")
    check("sandbox: package nil io nil require nil load nil sandboxed true" in log, "sandbox: package, io, require and load are not there")
    check("sandbox: shims table nil function table nil nil" in log, "sandbox: bit and unpack are there, loadstring (as load) is not")
    check("sandbox: tick_rate 30.0" in log and "a map's own script may not change the tick rate" in log,
        "sandbox: a map's own script may not set the tick rate")
    check("execute_script: crash is not allowed" in log, "sandbox: execute_script(\"crash\") is refused")
    check("execute_script: core_save is not allowed" in log, "sandbox: core_save is refused")
    check("execute_script: game_speed is not allowed" in log, "sandbox: a refused global is refused where it is set")
    check("execute_script: map_reset is not allowed" in log, "sandbox: a refused function inside a form is refused")
    # (behind comments, crash and quit do nothing: the game plays on to its
    # last tick; the names are refused where the script compiler resolves
    # them, whatever text hides them)
    check("execute_script: debug_memory_by_file is not allowed" in log, "sandbox: debug_memory_* is refused")
    more = next((line for line in log.splitlines() if "console: more" in line), "")
    check(all(text not in more for text in ("8.8.4.4", "1.1.1.1", "2001:db8", "9.9.9.9")) and more.count("addr#") == 4,
        f"sandbox: IP:, player_, an IPv6 before a dot and IPv4 in IPv6 are tags: {more}")
    check("sandbox: after crash" in log, "sandbox: the script and the game go on")
    line = next((line for line in log.splitlines() if "console: addresses" in line), "")
    check("8.8.8.8" not in line and "192.168.1.5" not in line and "2001:db8" not in line and line.count("addr#") == 3,
        f"sandbox: addresses are tags: {line}")
    check("127.0.0.1:2302" in line and "::1" in line and "12:30:45" in line, "sandbox: loopback and times are left as they are")
    # (the names the game keeps from a map's own scripts are kept from its
    # Lua script's execute_script too; a downloaded map's on a downloaded map)
    functions, global_names, downloaded_functions, downloaded_globals = script_lists()
    check(len(functions) > 10 and len(global_names) > 3 and downloaded_functions and downloaded_globals,
        "lists: the game's lists were read from its source")
    log, ticks = run("lists", script_lists_script(functions, global_names), {"HALO_LUA_SANDBOX_ALL": "1"})
    check(ticks == TICKS, f"lists: the game played all {TICKS} ticks ({ticks})")
    missed = [name for name in functions + global_names if not script_refused(log, name)]
    check(not missed, f"lists: what no map's scripts may call or set is refused ({len(functions) + len(global_names)} names): {missed}")
    check("execute_script: cond is not allowed" not in log, "lists: cond, which the console compiles to if, is not refused")
    check("lists: done" in log, "lists: the script and the game go on")
    log, ticks = run("lists-downloaded", script_lists_script(downloaded_functions, downloaded_globals),
        {"HALO_LUA_SANDBOX_ALL": "1", "HALO_DOWNLOADED_MAPS": "*"})
    check(ticks == TICKS, f"lists, downloaded: the game played all {TICKS} ticks ({ticks})")
    missed = [name for name in downloaded_functions + downloaded_globals if not script_refused(log, name)]
    check(not missed, f"lists: what a downloaded map's scripts may not call or set is refused: {missed}")
    check("lists: done" in log, "lists, downloaded: the script and the game go on")

    log, ticks = run("tags", TAGS, {})
    check(ticks == TICKS, f"tags: the game played all {TICKS} ticks ({ticks})")
    check("tags: found true true nil" in log, "tags: get_tag finds the tags of an Xbox map by group and path")
    check("tags: group 77656170 path weapons\\pistol\\pistol by id true" in log, "tags: an Xbox map's tag has its group, path and id as Halo PC's index has them")
    check("tags: spawned true" in log, "tags: spawn_object spawns from an Xbox map's tag")
    check("tags: data 0" in log and "twiddlings: unknown read" in log, "tags: an Xbox map's tag data is not read (it is laid out as the Xbox has it)")

    log, ticks = run("writes", WRITES, {})
    check(ticks == TICKS, f"writes: the game played all {TICKS} ticks ({ticks})")
    check("writes: position true vitality true speed true" in log and "writes: name true" in log,
        "writes: a script that is not a map's own writes an object and a player as before")
    log, ticks = run("writes-map", WRITES, {"HALO_LUA_SANDBOX_ALL": "1"})
    check(ticks == TICKS, f"writes-map: the game played all {TICKS} ticks ({ticks})")
    check("writes: position true vitality true speed true" in log,
        "writes-map: a map's own script writes an object's position and vitality and a player's speed")
    check("writes: name false" in log and "writes: definition false type false unit false" in log,
        "writes-map: not an object's definition or type, nor a player's name or unit")

    return bool(failed)


if __name__ == "__main__":
    main()
