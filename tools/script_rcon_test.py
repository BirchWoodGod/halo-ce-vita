#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 The Chupathingy contributors
# SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
# SPDX-License-Identifier: GPL-3.0-or-later
"""The scripts' rcon end to end (port/linux/game/script_rcon.c,
server/docs/lua.md "Scripts' rcon"): a dedicated server running a SAPP
script, and a game joined to it running a Chimera script, in a private
network namespace of their own (only its loopback: nothing reaches or hears
the network). The two scripts talk as SAPP and Chimera scripts do on Custom
Edition:

  handshake  the server's script asks "|ngot_chimera?" with rprint, the
             client's script answers rcon "i_have_chimera", and the server's
             EVENT_COMMAND (environment 1) sets $has_chimera
  roundtrip  a line of 200 characters there, and its length back with the
             password the client's script gave
  burst      100 lines at once, every one heard, in order (the server paces
             them at 30 a second)

Each check is a line in the server's log ("check <name> PASS" or FAIL).
A pair of your own scripts runs the same way (--server-script, more than
once for several, and --client-script), with a small script of the test's
beside them on the server that logs each player's rcon command it sees
("rcon probe: ..."); then the logs' Lua lines are printed, nothing checked.

    python3 tools/script_rcon_test.py --server build/server-x64/chupathingyce-server \\
        --client build/linux64/chupathingy --maps ~/halo-maps/maps

Linux only (unshare -rn: a user and network namespace).
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

SERVER_SCRIPT = r'''api_version = "1.12.0.0"
local asked, burst_sent = {}, {}
function OnScriptLoad()
  add_var("has_chimera", 4)
  register_callback(cb.EVENT_JOIN, "OnJoin")
  register_callback(cb.EVENT_COMMAND, "OnCommand")
  for i = 1, 16 do if player_present(i) then OnJoin(i) end end
end
function OnJoin(i)
  set_var(i, "$has_chimera", 0)
  asked[i] = 0
  timer(2000, "Ask", i)
end
-- (asked again, as the scripts do, until the player's game answers)
function Ask(i)
  i = tonumber(i)
  if not player_present(i) or get_var(i, "$has_chimera") == "1" then return false end
  asked[i] = asked[i] + 1
  rprint(i, "|ngot_chimera?")
  if asked[i] >= 15 then cprint("check handshake FAIL no answer") return false end
  return true
end
function OnCommand(i, command, environment, password)
  if environment ~= 1 then return true end
  if command == "i_have_chimera" then
    set_var(i, "$has_chimera", 1)
    cprint("check handshake " .. (get_var(i, "$has_chimera") == "1" and "PASS" or "FAIL"))
    rprint(i, "|nrcon_ok " .. string.rep("x", 200))
    return false
  end
  if command:sub(1, 5) == "done " then
    local ok = #command == 205 and password == "password"
    cprint("check roundtrip " .. (ok and "PASS" or ("FAIL " .. #command .. " " .. tostring(password))))
    if not burst_sent[i] then
      burst_sent[i] = true
      for n = 1, 100 do rprint(i, "|nburst " .. n) end
    end
    return false
  end
  if command:sub(1, 6) == "burst " then
    cprint("check burst " .. (command == "burst 100 in order" and "PASS" or ("FAIL " .. command)))
    return false
  end
  return true
end
function OnScriptUnload() end
'''

# (beside a pair of your own: each player's rcon command, logged)
PROBE_SCRIPT = r'''api_version = "1.12.0.0"
function OnScriptLoad() register_callback(cb.EVENT_COMMAND, "OnCommand") end
function OnCommand(i, command, environment, password)
  if environment == 1 then cprint("rcon probe: player " .. i .. " sent " .. command) end
  return true
end
function OnScriptUnload() end
'''

CLIENT_SCRIPT = r'''clua_version = 2.056
set_callback("rcon message", "OnRcon")
local burst, in_order = 0, true
function OnRcon(message)
  if message == "|ngot_chimera?" then
    execute_script("rcon password i_have_chimera")
    return false
  end
  if message:sub(1, 9) == "|nrcon_ok" then
    execute_script("rcon password done " .. message:sub(11))
    return false
  end
  if message:sub(1, 8) == "|nburst " then
    burst = burst + 1
    if tonumber(message:sub(9)) ~= burst then in_order = false end
    if burst == 100 then execute_script("rcon password burst " .. burst .. (in_order and " in order" or " out of order")) end
    return false
  end
end
'''


def make_root(base, maps, name):
    root = base / name
    for sub in ("home", "saves", "data"):
        (root / sub).mkdir(parents=True)
    os.symlink(os.path.abspath(maps), root / "data" / "maps")
    return root


def common_env(root):
    return {
        "PATH": os.environ.get("PATH", "/usr/bin:/bin"),
        "HOME": str(root / "home"),
        "HALO_DATA_ROOT": str(root / "data"),
        "HALO_SAVE_ROOT": str(root / "saves"),
        "HALO_UPDATE_AUTO": "false",
        "HALO_DISCORD_APPLICATION": "",
        "HALO_CRASH_REPORTS": "no",
        "HALO_NET_ONLINE": "false",
        "HALO_NET_LIST_GAMES": "false",
        "HALO_NET_REPORT_GAMES": "false",
        "HALO_NET_BROWSER": "http://127.0.0.1:9",
        "HALO_NET_JOIN_FROM_CLIPBOARD": "false",
        "HALO_NET_ALLOW_UPNP": "false",
        "HALO_NET_MAPS_URL": "",
        "HALO_DEDICATED_PUBLIC": "false",
        "SDL_VIDEO_DRIVER": "dummy",
        "SDL_AUDIO_DRIVER": "dummy",
    }


def run(args):
    base = Path(tempfile.mkdtemp(prefix="script-rcon-", dir=args.work))
    server_root = make_root(base, args.maps, "server")
    client_root = make_root(base, args.maps, "client")

    lua = server_root / "data" / "sapp" / "lua"
    lua.mkdir(parents=True)
    names = []
    if args.server_script:
        (lua / "rcon_probe.lua").write_text(PROBE_SCRIPT)
        names.append("rcon_probe")
        for script in args.server_script:
            shutil.copy(script, lua / Path(script).name)
            names.append(Path(script).stem)
    else:
        (lua / "rcon_test.lua").write_text(SERVER_SCRIPT)
        names.append("rcon_test")
    for library in args.library:
        shutil.copy(library, lua / Path(library).name)
    for data in args.server_data:
        # (a script's own data: --server-data <script>:<file>:<path under its data folder>)
        script, source, target = data.split(":", 2)
        destination = lua / "data" / script / Path(target.replace("\\", "/"))
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy(source, destination)
    (server_root / "data" / "sapp" / "init.txt").write_text("lua 1\n" + "".join(f"lua_load {name}\n" for name in names))
    (server_root / "data" / "playlists").mkdir()
    (server_root / "data" / "playlists" / "test.txt").write_text(f"{args.map} slayer\n")

    scripts = client_root / "data" / "lua" / "scripts" / "global"
    scripts.mkdir(parents=True)
    client_script = Path(args.client_script).read_text() if args.client_script else CLIENT_SCRIPT
    (scripts / (Path(args.client_script).name if args.client_script else "rcon_test.lua")).write_text(client_script)

    server_env = common_env(server_root)
    server_env.update(HALO_DEDICATED="playlists/test.txt", HALO_DEDICATED_CONTROL="off", HALO_DEDICATED_CONSOLE="true",
                      HALO_DEDICATED_LINK="false", HALO_DEDICATED_MINIMUM_PLAYERS="1", HALO_NET_ADDRESS="127.0.0.2",
                      HALO_NET_BROADCAST="127.0.0.3")
    client_env = common_env(client_root)
    client_env.update(HALO_LUA_SCRIPTS="true", HALO_NETWORK_TEST="join", HALO_TEST_INPUT="bot:7",
                      HALO_NULL_RENDERER="1", HALO_EXIT_AFTER=str(args.seconds), HALO_NET_ADDRESS="127.0.0.3",
                      HALO_NET_BROADCAST="127.0.0.2")
    if "LD_LIBRARY_PATH" in os.environ:
        client_env["LD_LIBRARY_PATH"] = os.environ["LD_LIBRARY_PATH"]

    def quoted(env):
        return " ".join(f"{key}={subprocess.list2cmdline([value])}" for key, value in env.items())

    # (both in one namespace: its loopback only, the two copies on two of its
    # addresses, neither 127.0.0.1, which each copy takes for itself)
    script = f"""ip link set lo up
cd {subprocess.list2cmdline([str(server_root / 'data')])}
env -i {quoted(server_env)} {subprocess.list2cmdline([os.path.abspath(args.server)])} \\
    < {subprocess.list2cmdline([str(base / 'console')])} > {subprocess.list2cmdline([str(base / 'server.log')])} 2>&1 &
SERVER=$!
sleep 6
cd {subprocess.list2cmdline([str(client_root / 'data')])}
env -i {quoted(client_env)} timeout {args.seconds + 30} {subprocess.list2cmdline([os.path.abspath(args.client)])} \\
    > {subprocess.list2cmdline([str(base / 'client.log')])} 2>&1
printf 'lua_unload %s\\n' {" ".join(names)} > {subprocess.list2cmdline([str(base / 'console')])} &
sleep 2
kill $SERVER 2>/dev/null
wait $SERVER 2>/dev/null
"""
    os.mkfifo(base / "console")
    # (the console's pipe held open for the server until the end)
    holder = subprocess.Popen(["sh", "-c", f"exec 3>{subprocess.list2cmdline([str(base / 'console')])}; exec sleep "
                               f"{args.seconds + 60}"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        subprocess.run(["unshare", "-rn", "sh", "-c", script], timeout=args.seconds + 120, check=False)
    finally:
        holder.kill()

    def debug(root):
        for candidate in (root / "saves" / "logs" / "debug.txt", root / "data" / "logs" / "debug.txt"):
            if candidate.is_file():
                return candidate.read_text(errors="replace")
        return ""

    server_log, client_log = debug(server_root), debug(client_root)
    print(f"runs in {base}")
    checks = re.findall(r"lua: check (\S+) (PASS|FAIL.*)", server_log)
    for line in server_log.splitlines():
        if re.search(r"lua: |Delta Peer: machine", line):
            if args.verbose or args.server_script or "check " in line or "error" in line:
                print("server:", line)
    for line in client_log.splitlines():
        if re.search(r"lua: |Delta Peer: the host|network test: join", line):
            if args.verbose or args.server_script or "error" in line or re.search(r"\brcon\b", line):
                print("client:", line)
    if args.server_script or args.client_script:
        return 0
    wanted = ["handshake", "roundtrip", "burst"]
    results = {name: result for name, result in checks}
    failed = 0
    for check in wanted:
        result = results.get(check, "FAIL never reached")
        print(f"{check}: {result}")
        failed += result != "PASS"
    return 1 if failed else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--server", required=True, help="the dedicated server (build/server-x64/chupathingyce-server)")
    parser.add_argument("--client", required=True, help="the game (build/linux64/chupathingy)")
    parser.add_argument("--maps", required=True, help="a maps folder (linked, never copied)")
    parser.add_argument("--map", default="bloodgulch")
    parser.add_argument("--seconds", type=int, default=60, help="how long the client plays")
    parser.add_argument("--work", default=None, help="where the runs go (a temporary folder by default)")
    parser.add_argument("--server-script", action="append", default=[],
                        help="a SAPP script of your own, instead of the test's (again for more)")
    parser.add_argument("--server-data", action="append", default=[],
                        help="a file for a script's data folder: <script>:<file>:<path in its folder>")
    parser.add_argument("--client-script", help="a Chimera script of your own, instead of the test's")
    parser.add_argument("--library", action="append", default=[], help="a module the server's script requires")
    parser.add_argument("--verbose", action="store_true")
    args = parser.parse_args()
    if not sys.platform.startswith("linux"):
        sys.exit("Linux only (unshare -rn)")
    if args.work:
        os.makedirs(args.work, exist_ok=True)
    sys.exit(run(args))


if __name__ == "__main__":
    main()
