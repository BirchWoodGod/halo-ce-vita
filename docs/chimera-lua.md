# Chimera Lua scripts

Chupathingy runs Lua scripts written for
[Chimera](https://github.com/SnowyMouse/chimera)'s Lua API, the way Halo PC
with Chimera runs them. That covers your own scripts and the scripts some
Custom Edition maps carry inside the map file (Bigass is one).

They're on by default. One row turns them on and off: **CHIMERA SCRIPTS**,
on the MODS page of the setup screen's Settings and of the Guide's SETTINGS.
It's `lua.scripts` in `config.toml`.
Turn it off and no Chimera script runs: not yours and not a map's own.
SPV3 mode's own scripts are the one exception (see [spv3.md](spv3.md)).

If you played with `lua.scripts` off before 0.9.3, the game asks once
whether to turn it on. Your answer is kept.

## Where your scripts go

Put them in the data folder, the one that holds `maps`, laid out the way
Chimera lays out its `chimera` folder on Halo PC. You can copy your Halo PC
`chimera\lua` folder over as it is.

| Folder | What's in it |
| --- | --- |
| `chimera/lua/scripts/global` | Scripts that load with the first map and stay loaded |
| `chimera/lua/global` | The same (Chimera's older layout) |
| `chimera/lua/scripts/map` | `<map>.lua`, loaded with the map of that name and closed after it |
| `chimera/lua/modules` | What `require`, `loadfile` and `dofile` find |
| `chimera/lua/data` | Where a script's files go |

The `lua` folder beside `maps` (the layout earlier versions used) works the
same way, with the same subfolders.

Global scripts load in the order of their names, ignoring case, the way
Windows lists them for Chimera. A script whose name is already loaded from
another of these folders is skipped. The log says so.

## A map's own script

Chimera can store a script inside a map's cache header. When a map has one
and you have no `<map>.lua` of your own for it, the map's script runs.
Your own script for the map replaces it, as on Chimera.

On Halo PC, Chimera runs a map's own script only for the maps on its list,
or for every map if you set its `memory.load_embedded_lua`. Here the one
setting decides for every map. The log names the map by the SHA-256 of its
file, not by the checksum in its header.

## What scripts can do

Scripts here can do less than Chimera's global scripts, which can do
anything a program can. Your own scripts get these limits:

- No native code. `.dll` plugins and Lua C modules never load.
  `package.loadlib`, bytecode and the `debug` library aren't there.
- No `os.execute`, `os.exit`, `os.remove`, `os.rename`, `os.tmpname` or
  `io.popen`.
- `require`, `loadfile` and `dofile` read `.lua` files from the
  `modules` folder next to the script's `scripts` folder only.
- `io.open` reads and writes files in the `data` folder next to the
  script's `scripts` folder only (`chimera/lua/data` or `lua/data`). Scripts
  in the same folder share it. Once it holds more than 64 MB or 10,000
  files and folders, or a path goes more than 16 folders down, opening a
  file for writing fails.
- Memory reads and writes go through Twiddlings. It translates the Halo PC
  addresses a script uses into this game's memory, and refuses the ones it
  doesn't know. No address is ever used as it is. Turning `lua.twiddlings`
  off makes every read 0 and refuses every write.
- A script's Lua memory is limited to 64 MB.
- A call into a script (its first run, a callback, a timer) has to finish
  in time: 5 seconds for the first run, 1 second for anything else, and
  all its calls in a tick's time (1/30 s) together get 20 ms (its map's load
  aside). A script that runs longer is stopped with an error, named in the
  log, and closed at the next tick.
- A pattern match (`string.find`, `match`, `gmatch`, `gsub`) that takes
  more than 20 million steps stops with an error ("pattern takes too
  long"): some patterns backtrack for minutes, where the time limit can't
  reach.
- `setmetatable` refuses a metatable with a `__gc` field, and an open
  file's metatable isn't given out: Lua runs finalizers where the time
  limit can't reach.
- Anything a script prints, to the console or the log, has every IP
  address written as a tag (`addr#3f2a9c`), except loopback and
  unspecified addresses. `debug.log_addresses` writes them whole.

A map's own script gets a tighter sandbox, Chimera's map sandbox and more:

- No `io`, `load`, `loadfile`, `dofile`, `require` or `package`.
- `execute_script` can't name anything that crashes or quits the game,
  saves or loads cores, checkpoints or saved games, writes files, changes
  the profile, the controls, the mods or the game's speed, ends or skips
  the game, recompiles scripts, joins or leaves games, or runs a server
  (`crash`, `quit`, `core_*`, `sv_*`, `game_speed`, `game_won`,
  `connect` and the like). The names are refused where the script is
  compiled, so comments or nesting can't hide them; the expression is
  skipped and logged.
- It can't write the tag data's header.

## The log

Each script that loads is named in `logs/debug.txt`, in lines that start
with `lua:`. Errors are logged there too. So is anything a script asks
for that the game doesn't do yet, once per thing.
