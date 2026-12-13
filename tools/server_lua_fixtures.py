#!/usr/bin/env python3
"""Runs public SAPP Lua scripts on the dedicated server as fixtures
(port/linux/game/lua_sapp.c, server/docs/lua.md): each script alone on a
server of its own, in a private network namespace (loopback only: nothing
reaches or hears the network), with system link test machines
(tools/system_link_bots.py) as its players. It reports, for each script,
whether it loaded, which of its callbacks were called, its errors, and
what it asked for that the server does not do.

    python3 tools/server_lua_fixtures.py --server build/server-x64/chupathingyce-server \\
        --maps ~/halo-maps/maps --fixtures altis --fixtures spclib

The fixtures are fetched at test time at a fixed commit and never kept in
this repository: aLTis's scripts (aLTis94/Halo_CE, no license: read and run
here only) and Chalwk's SPCLib (MIT, Jericho Crosby), thank you both. A
folder of your own scripts works too (--fixtures DIR).

Each run: a data folder of links to the maps, sapp/lua/<script>.lua (and
the fixture's libraries), sapp/init.txt loading it and the driver script
below, a playlist of one game (its game type picked by the script's name
where it needs one), the server started with its console on a pipe, the
test machines joined; some console commands typed while the game plays
(the scripts' EVENT_COMMAND), then lua_unload, which logs each callback's
calls. Linux only (unshare -rn: a user and network namespace).

The verdict, per script:
  works      loaded, no Lua error, still loaded at the end, a callback
             called, and nothing it asked for went unanswered
  partial    the same, but it asked for something the server doesn't do
             (it ran, without that part)
  loads      loaded, but an error, it was stopped during the game, or no
             callback of its was called
  no-load    did not load (the log's reason)
  halted     the server stopped with an assert or crash while it ran
and "needs": what it asked for that the server answered with nothing
(functions, signatures, addresses), from the log.
"""

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

FIXTURES = {
    "altis": ("https://github.com/aLTis94/Halo_CE.git", "eca791de4e4e2734ffef3647f95fe457fea1e8d3", ".", ["offsets.lua"]),
    "spclib": ("https://github.com/Chalwk/SPCLib.git", "5a2c9af6688c7ebc04d6f49cca31bf83795efb2c", "sapp", []),
}
SPCLIB_LIBRARIES = "libraries"

# the game type a script needs to do anything, by its name
GAME_TYPES = {
    "best_lap": "race", "race_desync_fix": "race", "oddball": "oddball", "headhunter": "king",
    "ctf_ffa": "ctf", "forkball": "oddball", "halo_ring": "slayer",
}

# a script of ours loaded after each fixture: makes things happen that
# system link test machines don't do by themselves (a death, a weapon)
DRIVER = r'''api_version = "1.12.0.0"
local step = 0
function OnScriptLoad() register_callback(cb.EVENT_GAME_START, "DriverStart") if get_var(0, "$gt") ~= "n/a" then DriverStart() end end
function DriverStart() step = 0 timer(4000, "DriverStep") end
function DriverStep()
  step = step + 1
  if step == 2 then for i = 1, 16 do if player_alive(i) then kill(i) break end end end
  if step == 3 then for i = 1, 16 do if player_alive(i) then
    local d = get_dynamic_player(i) local x, y, z = read_vector3d(d + 0x5C)
    local w = spawn_object("weap", "weapons\\assault rifle\\assault rifle", x, y, z + 0.5)
    if w ~= 0 then assign_weapon(w, i) end break end end end
  if step == 4 then for i = 1, 16 do if player_alive(i) then execute_command("st " .. i) break end end end
  return step < 6
end
function OnScriptUnload() end
'''

# Twiddlings' regression scripts (#2106): an object's position (Halo PC's
# +0x5C) written and read back, and a player's vehicle (+0x11C) found and
# moved. Each prints "check <name> PASS" or "check <name> FAIL ..."
TWIDDLINGS_FIXTURES = {
    "move_vehicle": r'''api_version = "1.12.0.0"
local vehicle, step
local function find_vehicle()
  for _, path in ipairs({"vehicles\\warthog\\mp_warthog", "vehicles\\warthog\\warthog", "vehicles\\ghost\\ghost_mp", "vehicles\\ghost\\ghost"}) do
    local v = spawn_object("vehi", path, 40, -80, 2)
    if v ~= 0 then return v end
  end
  local table = read_dword(read_dword(sig_scan("8B0D????????8B513425FFFF00008D") + 2))
  local count, first = read_word(table + 0x2E), read_dword(table + 0x34)
  for i = 0, count - 1 do
    local object = read_dword(first + i * 0xC + 0x8)
    if object ~= 0 and read_word(object + 0xB4) == 1 then return read_word(first + i * 0xC) * 0x10000 + i end
  end
  return 0
end

function OnScriptLoad() register_callback(cb.EVENT_GAME_START, "Start") if get_var(0, "$gt") ~= "n/a" then Start() end end
function Start() step = 0 timer(3000, "Step") end
function Step()
  step = step + 1
  if step == 1 then
    vehicle = find_vehicle()
    if vehicle == 0 then cprint("check move_vehicle FAIL no vehicle") return false end
    return true
  end
  local m = get_object_memory(vehicle)
  if m == 0 then cprint("check move_vehicle FAIL no memory") return false end
  write_vector3d(m + 0x5C, 45, -85, 3)
  local x, y, z = read_vector3d(m + 0x5C)
  if math.abs(x - 45) < 0.01 and math.abs(y + 85) < 0.01 and math.abs(z - 3) < 0.01 then cprint("check move_vehicle PASS")
  else cprint(string.format("check move_vehicle FAIL read %.2f %.2f %.2f", x, y, z)) end
  return false
end
''',
    "player_vehicle": r'''api_version = "1.12.0.0"
local vehicle, player, step
local function find_vehicle()
  for _, path in ipairs({"vehicles\\warthog\\mp_warthog", "vehicles\\warthog\\warthog", "vehicles\\ghost\\ghost_mp", "vehicles\\ghost\\ghost"}) do
    local v = spawn_object("vehi", path, 40, -80, 2)
    if v ~= 0 then return v end
  end
  local table = read_dword(read_dword(sig_scan("8B0D????????8B513425FFFF00008D") + 2))
  local count, first = read_word(table + 0x2E), read_dword(table + 0x34)
  for i = 0, count - 1 do
    local object = read_dword(first + i * 0xC + 0x8)
    if object ~= 0 and read_word(object + 0xB4) == 1 then return read_word(first + i * 0xC) * 0x10000 + i end
  end
  return 0
end

function OnScriptLoad() register_callback(cb.EVENT_GAME_START, "Start") if get_var(0, "$gt") ~= "n/a" then Start() end end
function Start() step = 0 timer(3000, "Step") end
function Step()
  step = step + 1
  if step == 1 then
    for i = 1, 16 do if player_alive(i) then player = i break end end
    if not player then step = 0 return true end
    local d = get_dynamic_player(player)
    local x, y, z = read_vector3d(d + 0x5C)
    vehicle = find_vehicle()
    if vehicle == 0 then cprint("check player_vehicle FAIL no vehicle") return false end
    local vm = get_object_memory(vehicle)
    write_vector3d(vm + 0x5C, x + 3, y, z + 1)
    enter_vehicle(vehicle, player, 0)
    return true
  end
  local d = get_dynamic_player(player)
  if d == 0 then cprint("check player_vehicle FAIL player gone") return false end
  local parent = read_dword(d + 0x11C)
  if parent ~= vehicle then
    if step < 6 then return true end
    cprint(string.format("check player_vehicle FAIL parent %x vehicle %x", parent, vehicle)) return false
  end
  local m = get_object_memory(parent)
  write_vector3d(m + 0x5C, 50, -90, 4)
  local x, y, z = read_vector3d(m + 0x5C)
  if math.abs(x - 50) < 0.01 and math.abs(y + 90) < 0.01 then cprint("check player_vehicle PASS")
  else cprint(string.format("check player_vehicle FAIL read %.2f %.2f %.2f", x, y, z)) end
  return false
end
''',
}

CONSOLE = ["sv_players", "help", "stats", "info", "test_command 1", "lua_list"]


def fetch(name, work, network=True):
    """the fixture's scripts and libraries (fetched first, before the
    namespace, which has no network)"""
    url, commit, folder, skip = FIXTURES[name]
    target = work / "fixtures" / name
    if not network:
        return scripts_of(name, target, folder, skip)
    if not (target / ".git").is_dir():
        target.mkdir(parents=True, exist_ok=True)
        subprocess.run(["git", "init", "-q"], cwd=target, check=True)
        subprocess.run(["git", "remote", "add", "origin", url], cwd=target, check=True)
    subprocess.run(["git", "fetch", "-q", "--depth", "1", "origin", commit], cwd=target, check=False)
    if subprocess.run(["git", "checkout", "-q", "FETCH_HEAD"], cwd=target).returncode != 0:
        # (a short commit name: the whole history, then that commit)
        subprocess.run(["git", "fetch", "-q", "origin"], cwd=target, check=True)
        subprocess.run(["git", "checkout", "-q", commit], cwd=target, check=True)
    return scripts_of(name, target, folder, skip)


def scripts_of(name, target, folder, skip):
    base = target / folder
    scripts = sorted(p for p in (base.rglob("*.lua") if folder != "." else base.glob("*.lua"))
                     if p.name not in skip and "Old Scripts" not in p.parts)
    libraries = sorted((target / SPCLIB_LIBRARIES).glob("*.lua")) if name == "spclib" else []
    return scripts, libraries


def script_name(path):
    return re.sub(r"[^A-Za-z0-9_.-]", "_", path.stem)


def run_one(args, work, script, libraries, index):
    name = script_name(script)
    run = work / "runs" / f"{index:03d}_{name}"
    shutil.rmtree(run, ignore_errors=True)
    data = run / "data"
    (data / "sapp" / "lua").mkdir(parents=True)
    (data / "playlists").mkdir()
    (run / "saves").mkdir()
    (run / "home").mkdir()
    os.symlink(os.path.abspath(args.maps), data / "maps")
    if args.maps_ce:
        os.symlink(os.path.abspath(args.maps_ce), data / "maps_ce")
    for library in libraries:
        shutil.copy(library, data / "sapp" / "lua" / library.name)
    shutil.copy(script, data / "sapp" / "lua" / f"{name}.lua")
    (data / "sapp" / "lua" / "fixture_driver.lua").write_text(DRIVER)
    (data / "sapp" / "init.txt").write_text(f"lua 1\nlua_load {name}\nlua_load fixture_driver\n")
    game_type = GAME_TYPES.get(name, "slayer")
    (data / "playlists" / "test.txt").write_text(f"{args.map} {game_type}\n")
    env = dict(os.environ, HOME=str(run / "home"), HALO_DATA_ROOT=str(data), HALO_SAVE_ROOT=str(run / "saves"),
               HALO_DEDICATED="playlists/test.txt", HALO_NET_ONLINE="false", HALO_NET_LIST_GAMES="false",
               HALO_NET_REPORT_GAMES="false", HALO_DEDICATED_PUBLIC="false", HALO_DEDICATED_CONTROL="off",
               HALO_DEDICATED_CONSOLE="true", HALO_DEDICATED_LINK="false", HALO_NET_BROWSER="http://127.0.0.1:9",
               HALO_DEDICATED_MINIMUM_PLAYERS="1", HALO_UPDATE_AUTO="false", HALO_NET_ADDRESS="127.0.0.1",
               HALO_NET_BROADCAST="127.0.0.255")
    server = subprocess.Popen([os.path.abspath(args.server)], cwd=data, env=env, stdin=subprocess.PIPE,
                              stdout=open(run / "out.log", "wb"), stderr=subprocess.STDOUT)
    time.sleep(5)
    bots = subprocess.Popen([sys.executable, str(ROOT / "tools" / "system_link_bots.py"), "--machines",
                             str(args.bots), "--start", "--seconds", str(args.seconds)],
                            stdout=open(run / "bots.log", "wb"), stderr=subprocess.STDOUT)
    started = time.time()
    typed = 0
    while time.time() - started < args.seconds:
        time.sleep(1)
        elapsed = time.time() - started
        if typed < len(CONSOLE) and elapsed > 20 + typed * 3:
            try:
                server.stdin.write((CONSOLE[typed] + "\n").encode())
                server.stdin.flush()
            except OSError:
                pass
            typed += 1
        if server.poll() is not None:
            break
    try:
        server.stdin.write(f"lua_unload {name}\n".encode())
        server.stdin.flush()
        time.sleep(2)
        server.stdin.close()
    except OSError:
        pass
    for process in (bots, server):
        if process.poll() is None:
            process.terminate()
    for process in (bots, server):
        try:
            process.wait(10)
        except subprocess.TimeoutExpired:
            process.kill()
    return judge(name, run)


def judge(name, run):
    log = ""
    for candidate in (run / "data" / "logs" / "debug.txt", run / "saves" / "logs" / "debug.txt"):
        if candidate.is_file():
            log = candidate.read_text(errors="replace")
            break
    lines = [line for line in log.splitlines() if "lua: " in line]
    mine = [line for line in lines if f"{name}" in line]
    result = {"script": name, "loaded": any(f"sapp\\lua\\{name}.lua: loaded" in line for line in lines)}
    errors = [line.split("lua: ", 1)[1] for line in mine if ": error: " in line]
    result["errors"] = errors[:8]
    result["error_count"] = len(errors)
    called = [line for line in mine if "callbacks called:" in line]
    result["callbacks"] = called[-1].split("callbacks called:", 1)[1].split(";")[0].strip() if called else ""
    result["unloaded_at_end"] = bool(called)
    result["stopped"] = any("stopped" in line and name in line for line in mine)
    reasons = [line.split("lua: ", 1)[1] for line in mine if "did not load" in line or "not loaded" in line or
               "has no api_version" in line or "OnScriptLoad failed" in line]
    result["load_errors"] = reasons[:4]
    needs = set()
    for line in lines:
        text = line.split("lua: ", 1)[1]
        if text.startswith(f"{name}: ") or text.startswith("twiddlings:") or text.startswith("execute_command:") or \
                text.startswith("SAPP's"):
            for pattern in (r"(\w+) is not supported yet", r"sig_scan: (\S+) is not one",
                            r"execute_command: (\S+) is not a command", r"twiddlings: (?:unknown read|write refused) at (.+)",
                            r"twiddlings: (?:read|write) at the server's (0x[0-9a-f]+)", r"(\S+) is not allowed",
                            r"get_var: no variable (\S+)", r"(\S+) is SAPP's own feature"):
                match = re.search(pattern, text)
                if match:
                    needs.add(match.group(1))
    result["needs"] = sorted(needs)
    # (the server halted: an assert, a crash)
    result["server_halted"] = any("EXCEPTION" in line for line in log.splitlines())
    checks = [line.split("check ", 1)[1] for line in lines if re.search(r"lua: check \S+ (PASS|FAIL)", line)]
    result["checks"] = checks
    if result["server_halted"]:
        result["verdict"] = "halted"
    elif not result["loaded"]:
        result["verdict"] = "no-load"
    elif errors or result["stopped"] or not called or result["callbacks"] in ("", "none") or \
            any(" FAIL" in check for check in checks):
        result["verdict"] = "loads"
    elif result["needs"]:
        result["verdict"] = "partial"
    else:
        result["verdict"] = "works"
    return result


SAPP_SOURCE = ROOT / "port" / "linux" / "game" / "lua_sapp.c"
# what SAPP has that this server leaves out on purpose, each with why (a
# name missing from the binding without a note here fails the checklist)
CHECKLIST_NOTES = {
    "spawn_object_location": "not yet (no named locations): logged once",
    "$area": "SAPP's custom areas: none here",
    "$ename": "SAPP's cevent: none here",
    "$snapscore": "SAPP's aim snap detector: none here",
}


def checklist(work):
    """SPCLib's SAPP API definition (functions, callbacks, variables) held
    against the binding's names in lua_sapp.c"""
    definition = work / "fixtures" / "spclib" / "reference" / "apis" / "sapp" / "sapp.lua"
    text = definition.read_text(errors="replace")
    source = SAPP_SOURCE.read_text(errors="replace")
    # (the script's own On... functions are not the API's)
    functions = sorted(name for name in set(re.findall(r"^function (\w+)\(", text, re.M)) if not name.startswith("On"))
    callbacks = sorted(set(re.findall(r"---@field (EVENT_\w+)", text)))
    variables = sorted(set(re.findall(r'--- \| "(\$\w+)"', text)))
    bound = set(re.findall(r'\{ "(\w+)", sapp_lua_\w+ \}', source))
    bound |= {f"read_{n}" for n in re.findall(r'\{ "(\w+)", _sapp_\w+ \}', source)}
    bound |= {f"write_{n}" for n in re.findall(r'\{ "(\w+)", _sapp_\w+ \}', source)}
    bound |= set(re.findall(r'lua_register\(state, "(\w+)"', source))
    listed = re.search(r"char const \*const unsupported\[\] =\s*\{([^}]*)\}", source)
    unsupported = set(re.findall(r'"(\w+)"', listed.group(1))) if listed else set()
    events = set(re.findall(r'"(EVENT_\w+)"', source))
    never = re.search(r"sapp_event_never_raised\[number_of_sapp_events\] =\s*\{([^}]*)\}", source)
    order = re.findall(r'"(EVENT_\w+)"', source[source.index("sapp_event_names[number_of_sapp_events]"):
                                                   source.index("sapp_event_never_raised")])
    flags = re.findall(r"TRUE|FALSE", never.group(1)) if never else []
    not_raised = {order[i] for i, flag in enumerate(flags) if flag == "TRUE" and i < len(order)}
    answered = set(re.findall(r'_stricmp\(name, "(\$\w+)"\)', source))
    failures = 0

    def report(kind, names, have, partial=()):
        nonlocal failures
        done = [n for n in names if n in have and n not in partial]
        noted = [n for n in names if n not in have and n in CHECKLIST_NOTES]
        part = [n for n in names if n in partial]
        missing = [n for n in names if n not in have and n not in CHECKLIST_NOTES]
        print(f"{kind}: {len(done)} of {len(names)} bound" + (f", {len(part)} accepted but never raised" if part else "")
              + (f", {len(noted)} left out with a note" if noted else ""))
        for name in part:
            print(f"    accepted, never raised: {name}")
        for name in noted:
            print(f"    left out: {name}: {CHECKLIST_NOTES[name]}")
        for name in missing:
            print(f"    MISSING: {name}")
        failures += len(missing)

    report("functions", functions, bound | (unsupported - {"spawn_object_location"}))
    report("callbacks", callbacks, events, not_raised)
    report("variables", variables, answered)
    return failures


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--server")
    parser.add_argument("--maps", help="the Xbox maps folder")
    parser.add_argument("--maps-ce", help="a Custom Edition maps folder (maps_ce)")
    parser.add_argument("--map", default="bloodgulch")
    parser.add_argument("--fixtures", action="append", default=[],
                        help="altis, spclib, twiddlings (#2106's regression scripts), or a folder of scripts")
    parser.add_argument("--work", default=str(ROOT / "build" / "server-lua-fixtures"))
    parser.add_argument("--only", action="append", help="this script alone (by name; more than once: these)")
    parser.add_argument("--seconds", type=int, default=60)
    parser.add_argument("--bots", type=int, default=2)
    parser.add_argument("--json", help="write the results here too")
    parser.add_argument("--checklist", action="store_true",
                        help="only hold SPCLib's SAPP API definition against the binding (no server run)")
    args = parser.parse_args()

    if args.checklist:
        work = Path(args.work)
        fetch("spclib", work)
        return 1 if checklist(work) else 0

    if not args.server or not args.maps:
        parser.error("--server and --maps are needed to run scripts")
    if not sys.platform.startswith("linux"):
        sys.exit("Linux only (a private network namespace for each run)")
    work = Path(args.work)
    work.mkdir(parents=True, exist_ok=True)
    if os.environ.get("SERVER_LUA_NAMESPACE") != "1":
        for fixture in args.fixtures or ["altis"]:
            if fixture in FIXTURES:
                fetch(fixture, work)
        # (a user and network namespace of its own: loopback only)
        os.execvp("unshare", ["unshare", "-rn", "env", "SERVER_LUA_NAMESPACE=1", sys.executable,
                              os.path.abspath(__file__), *sys.argv[1:]])
    subprocess.run(["ip", "link", "set", "lo", "up"], check=True)

    jobs = []
    for fixture in args.fixtures or ["altis"]:
        if fixture == "twiddlings":
            folder = work / "fixtures" / "twiddlings"
            folder.mkdir(parents=True, exist_ok=True)
            for name, text in TWIDDLINGS_FIXTURES.items():
                (folder / f"{name}.lua").write_text(text)
            scripts, libraries = sorted(folder.glob("*.lua")), []
        elif fixture in FIXTURES:
            scripts, libraries = fetch(fixture, work, network=False)
        else:
            scripts, libraries = sorted(Path(fixture).glob("*.lua")), []
        for script in scripts:
            if args.only and script_name(script) not in args.only:
                continue
            jobs.append((script, libraries))
    results = []
    for index, (script, libraries) in enumerate(jobs):
        result = run_one(args, work, script, libraries, index)
        results.append(result)
        print(f"{result['verdict']:8} {result['script']:28} errors {result['error_count']:3}  "
              f"callbacks: {result['callbacks'] or '-'}" + (f"  needs: {', '.join(result['needs'])}"
                                                           if result['needs'] else ""), flush=True)
        for line in result["load_errors"] + result["errors"][:2] + result["checks"]:
            print(f"         {line}", flush=True)
    counts = {verdict: sum(1 for r in results if r["verdict"] == verdict)
              for verdict in ("works", "partial", "loads", "no-load", "halted")}
    print(f"\n{len(results)} scripts: {counts['works']} work, {counts['partial']} run without something they asked for, "
          f"{counts['loads']} load with errors or no callbacks, {counts['no-load']} don't load, "
          f"{counts['halted']} halted the server")
    if args.json:
        Path(args.json).write_text(json.dumps(results, indent=1))
    return 0


if __name__ == "__main__":
    sys.exit(main())
