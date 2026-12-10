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
- what a script prints has every address but loopback written as a tag.

Usage: python3 tools/test_lua_sandbox.py --binary <game> --maps <Xbox maps>
(the game: build/linux64/chupathingy, or the Mac app's
Contents/MacOS/chupathingy).
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile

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

SANDBOX = {
    "sandbox.lua": (
        "clua_version = 2.056\n"
        "console_out('sandbox: package ' .. type(package) .. ' io ' .. type(io) .. ' require ' .. type(require)\n"
        "  .. ' load ' .. type(load) .. ' sandboxed ' .. tostring(sandboxed))\n"
        "function OnTick()\n"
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


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--binary", required=True)
    parser.add_argument("--maps", required=True)
    parser.add_argument("--work", help="folder for the runs (default: a temporary one)")
    arguments = parser.parse_args()
    work = arguments.work or tempfile.mkdtemp(prefix="lua-sandbox-")
    failures = []

    def check(condition, what):
        print(("ok   " if condition else "FAIL ") + what)
        if not condition:
            failures.append(what)

    log, ticks = play(arguments.binary, arguments.maps, work, "loops", LOOPS, {})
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
    check("loop_tick.lua: closed" in log, "loops: the stopped script is closed")
    check("alive 200" in log, "loops: the other scripts run on")

    log, ticks = play(arguments.binary, arguments.maps, work, "sandbox", SANDBOX, {"HALO_LUA_SANDBOX_ALL": "1"})
    check(ticks == TICKS, f"sandbox: the game played all {TICKS} ticks ({ticks})")
    check("sandbox: package nil io nil require nil load nil sandboxed true" in log, "sandbox: package, io, require and load are not there")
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

    if failures:
        print(f"{len(failures)} failed (runs in {work})")
        sys.exit(1)
    if not arguments.work:
        shutil.rmtree(work, ignore_errors=True)
    print("all passed")


if __name__ == "__main__":
    main()
