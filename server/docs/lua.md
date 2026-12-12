# Lua scripts (SAPP's API)

The server runs Lua scripts written for SAPP, the server mod Halo PC and
Custom Edition servers use. A SAPP script (a game mode, an admin tool, a
stats or ban script) goes in a folder beside your maps and loads with one
command, the way it does on a SAPP server. Your players need nothing: the
scripts run on the server alone.

Nothing runs until you load a script. A server with no `sapp` folder works
exactly as before.

## Where scripts go

In the data folder (the one with `maps` in it):

| Path | What it is |
| --- | --- |
| `sapp/init.txt` | Commands run once, when the server first hosts: `lua_load` lines, and any of the commands below. SAPP's own settings the server has no use for are skipped and named once in the log. |
| `sapp/lua/<name>.lua` | A script. `lua_load <name>` loads it. It stays loaded across games until `lua_unload <name>`. |
| `sapp/lua/` | Also where `require` finds a script's modules, such as `json.lua` or SPCLib's libraries. |
| `sapp/lua/data/<name>/` | The script's own data folder. Its files (bans, stats, aliases) go here. |

A minimal `sapp/init.txt`:

```
lua 1
lua_load my_script
```

You can also type these on the server's console, or run them from the
[startup commands](admin.md#startup-commands) file or the control API (an
admin's role is needed there).

## Commands

| Command | What it does |
| --- | --- |
| `lua_load <name>` | Loads `sapp/lua/<name>.lua` and calls its `OnScriptLoad`. |
| `lua_unload <name>` | Calls its `OnScriptUnload` and unloads it. |
| `lua_list` | The scripts loaded. |
| `lua_call <name> <function> [arguments]` | Calls a script's function, with the arguments as strings. |
| `lua 0` / `lua 1` | `0` unloads every script and keeps `lua_load` from loading more until `lua 1`. It's `1` when the server starts. |

The scripts' `execute_command` can run SAPP's own commands that this server
has, by their SAPP names: `k` (kick), `b` and `ipban` (ban), `kill`, `st`
(team), `s` (speed), `m` (move), `god`, `ungod`, `vexit`, `say`, `say_all`,
`rprint`, `msg_prefix`, `sv_map_next`, `map`, `sv_map_reset`, `scorelimit`,
`kills`, `deaths`, `assists`, `wdel`, `nades`, `ammo`, `mag`, `battery`,
`camo`, `disable_object`, `enable_object`, `disable_all_vehicles`,
`disable_all_objects`, `block_all_objects`, `block_all_vehicles`, `gravity`,
`w8` (in `execute_command_sequence`), and every `sv_`
command of the server's own ([admin.md](admin.md)). SAPP's netcode settings
(`use_new_vehicle_update_scheme`, `vehicle_incremental_rate`, `no_lead` and
the like) are accepted and do nothing: this server's netcode doesn't need
them. Other SAPP commands are skipped and named once in the log.

## What's the same and what's different

Scripts get SAPP 10.2.1's API: `register_callback` with the `cb` table, the
memory functions, `get_var`, players, objects, timers and messages. What
differs:

- **Lua 5.4, not LuaJIT.** The Lua 5.1 and LuaJIT pieces scripts lean on
  are there: `unpack`, `loadstring`, `table.getn`, `math.pow`, `math.mod`,
  the `bit` library, and `string.format("%d", 2.5)` dropping the fraction.
  `ffi` is not: native code (a `.dll`) is never loaded, and a script that
  needs one says so in the log.
- **The sandbox.** The same as the game's Chimera scripts
  ([docs/chimera-lua.md](../../docs/chimera-lua.md)): no `os.execute`, no
  `io.popen`, `io.open` inside the script's own data folder only, 64 MB of
  memory, a second per call and 20 ms per tick at most. A script that runs
  longer is stopped and unloaded, and the log says which.
- **Memory.** `get_dynamic_player`, `get_object_memory` and `get_player`
  give addresses whose reads and writes are moved from Halo PC's object and
  player layout onto this game's (the same translation the game's Chimera
  scripts use). An address the server doesn't know reads 0 and isn't
  written, named once in the log. Nothing a script writes ever goes into
  memory as it is.
- **`sig_scan` and the server's addresses.** Scripts find things in Halo
  PC's and Custom Edition's server programs by signature or by Custom
  Edition's address. The server answers the ones it knows with its own
  values, in Halo PC's layout: SAPP's profile folder (which points at the
  script's data folder), the object table, the tick counter, the tick the
  game began, the time limit, the game variant, the server's and players'
  names, each player's statistics, the server port and Race's globals. A script may write the time
  limit (the game's, in whole minutes) and the server's name; every other
  write into the server program is refused, its code above all, and named
  once in the log. Any other signature gives 0.
- **Tags.** `lookup_tag` and `spawn_object` by path work on Custom Edition
  maps.
- **`rprint`** goes to the player's console and their Chimera scripts, as
  on Custom Edition, for a Chupathingy player and a Custom Edition player
  (see [Scripts' rcon](#scripts-rcon)). Anyone else (a player on an
  older build or another version) gets it in their chat as the server's
  line, at most three a second, and the same line twice in a second only
  once (scripts that draw a HUD with `rprint` every tick would flood the
  chat otherwise).
- **Players** are numbered 1 up, as SAPP numbers them and as `sv_players`
  does.
- **`$ip`** is the player's real address, for the script only, so bans and
  alias lists work. Anything a script says or logs has every IP address taken
  out, in the chat, the console and the log alike.
- **`$hash`** stays the same for a player's copy of the game (it's made from
  their machine's id); for a Custom Edition player, from their address.
- **`$lvl`** is the player's role here: `1` a moderator, `3` an admin, `4`
  the owner, `-1` none.
- **Chat commands.** A chat line starting with `/` or `\` goes to the
  scripts' `EVENT_COMMAND` (environment 2) and is not shown in the chat. A
  moderator's command no script took runs as SAPP's command of that name.
- **Never raised:** `EVENT_SNAP`, `EVENT_CAMP`, `EVENT_AREA_ENTER`,
  `EVENT_AREA_EXIT`, `EVENT_CUSTOM`, `EVENT_ECHO`, `EVENT_LOGIN`,
  `EVENT_WARP` and `EVENT_STICK`. They're SAPP's own detectors and
  features. A script may register them; the log says once that they never
  come.
- **`gravity`** (the command, and a write of Halo PC's gravity global) lasts
  for the game: it's back to Halo's own when the map ends.
- **Not yet:** `spawn_object_location` does nothing (named once in the
  log): this server has no named locations. Players' names can't be changed
  by writing them.

The API list scripts are checked against is Chalwk's SAPP API definition
from [SPCLib](https://github.com/Chalwk/SPCLib) (MIT), thank you.

## Scripts' rcon

Server scripts and the players' Chimera scripts talk the way they do on
Custom Edition. A server script's `rprint(player, text)` is that player's
rcon response: their Chimera scripts' `rcon message` callback reads it first
(and may hide it: a marker line such as `|ngot_chimera?` is read, never
shown), then their console shows it. A Chimera script answers with
`execute_script("rcon <password> <command>")` (or the player types `rcon
<password> <command>` in the console), and the server's scripts get it as
`EVENT_COMMAND` with environment `1` and the password as the fourth
argument. Prop hunt, fake forge and every script with the `$has_chimera`
handshake work this way.

- Between this server and a Chupathingy player it rides Delta Peer: the
  capability `script_rcon` (bit 30) and two messages, SCRIPT_LINE (44, the
  server's line: its length, 3 reserved bytes, then up to 255 characters)
  and SCRIPT_COMMAND (45, a player's command: the password's length, up to
  31, the command's length, up to 255, 2 reserved bytes, the password, then
  the command), printable ASCII. The server sends a player at most 30 lines a
  second and keeps the rest in order (up to 512); it takes at most 30
  commands a second from a player.
- With a Custom Edition player it's Custom Edition's own rcon request and
  response: a line is cut at 80 characters, as their game shows it, and a
  command at 64.
- A player on another version or an older build gets `rprint`'s lines as the
  server's chat line, and has no way to answer.
- A line is sent as the script wrote it (SAPP's `|n` codes and all, which
  client scripts look for), but printable and with every address taken out.
  The console shows it without the codes.
- A player's rcon command reaches the scripts and nothing else. The password
  is for the scripts to read; it never runs one of the server's own commands.
  A player with a role here may run SAPP's own commands with it, as from
  chat.

## Testing scripts

`tools/server_lua_fixtures.py` (Linux) runs scripts on a server of their own,
one at a time, each in a private network namespace with only the loopback
address, so a test never reaches or hears the network. System link test
machines (`tools/system_link_bots.py`) join as players, a small driver
script makes a death and a weapon pickup happen, and a few console
commands are typed. For each script it says whether it loaded, which of its
callbacks were called, its errors, and what it asked for that the server
doesn't do:

```sh
python3 tools/server_lua_fixtures.py --server build/server-x64/chupathingyce-server \
    --maps /path/to/maps --fixtures altis --fixtures spclib
```

`--fixtures` takes aLTis's scripts (`altis`), Chalwk's SPCLib (`spclib`),
or a folder of your own. The first two are fetched at a fixed commit when the
test runs; they're never part of this repository.
`--fixtures twiddlings` runs two small checks of the memory translation (a
vehicle moved by writing its position, a player's vehicle found and moved).
`--checklist` holds SPCLib's list of SAPP's functions, callbacks and
variables against what the server has (`tools/test_server_lua.py` runs it
as a test).
