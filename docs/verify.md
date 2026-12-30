# Verifying Halo 2 / Halo 3 mode: replay checks and state traces

Code-level checks for the Halo 2 and Halo 3 modes (`--halo2`, `port/linux/game/halo2`), beside the picture comparisons.
Test builds only; nothing here runs unless its environment variable is set.

## Per-tick state trace (`HALO_STATE_TRACE`)

`port/linux/game/halo2/h2_state_trace.c`, called at the end of every game tick (through `determinism_check.c`'s tick
end, the place the determinism check hashes the state; Halo 2 mode builds only, so Halo CE's units are unchanged).

| Variable | Meaning |
|---|---|
| `HALO_STATE_TRACE=<file>` | write the trace (host path) |
| `HALO_STATE_TRACE_EVERY=<N>` | one tick in N (default every tick) |
| `HALO_STATE_TRACE_LABEL=<text>` | a `# label=` line naming the run |

With the determinism check (`HALO_DETERMINISM=record:<file>` / `replay:<file>`, `HALO_DETERMINISM_TICKS`,
`HALO_DETERMINISM_SEED`; see `tools/test_determinism.py`) a game's player actions are recorded and replayed, and the trace of
each run can be compared tick by tick.

## The format: `chupa-state-trace 1`

Plain text, CSV, one row per tick per player. Any program can write it: this build, or a tool reading an emulator's memory
so the same diff tool compares them.

```
# chupa-state-trace 1
# source=chupathingy          (or the name of the tool that wrote it)
# tick_rate=30
# game=halo3                  (halo1, halo2, halo3)
# map=levels\a10\a10          (the engine's map; in Halo 3 mode the kit the level is built on)
# label=h3-guardian           (the run's name)
tick,player,x,y,z,vx,vy,vz,yaw,pitch,body,shield,dead,weapon,mag,reserve,frags,plasmas,objects,actors,rng,h_objects,h_actors
120,0,2.37162733,0.0920117348,15.9252386,-0.234,-0.218,0,1.5708,0,1,1,0,assault_rifle,32,64,2,0,522,0,a0a90742,b6027e9e0df39e76,cbf29ce484222325
```

- `#` lines: `key=value` metadata (any other comment is ignored). The first non-comment line is the header; the order of
  columns is free and columns may be left out, so an emulator trace can hold only what its memory reads give.
- A cell may be empty (not known): it is not compared.
- `tick`: the game's tick (30 a second). An emulator trace uses the game's own tick counter (the last field of the game-time
  globals); line two traces up with the diff tool's `--offset` or `--align auto`.
- `player`: the player's absolute index (0 first). A row with `player` -1 holds only the globals of a tick with no player
  unit.

| Column | Unit / meaning |
|---|---|
| `x y z` | the player's unit position, world units |
| `vx vy vz` | its velocity, world units **a second** |
| `yaw pitch` | aiming direction, radians (yaw = atan2(j, i), pitch = asin(k) of the aiming vector) |
| `body shield` | vitality as a fraction of the maximum (0..1; a shield over-charge above 1) |
| `dead` | 1 once the unit is dead |
| `weapon` | the held weapon's tag name, last path part (free text) |
| `mag reserve` | rounds loaded / rounds in reserve of its first magazine (-1: no weapon) |
| `frags plasmas` | grenade counts (first two kinds) |
| `objects` | objects in the world |
| `actors` | AI actors |
| `rng` | the game's random seed after the tick, hex |
| `h_objects` | FNV-1a 64 of every object's index, tag, parent, position, velocities, facing and vitality (raw bits) |
| `h_actors` | FNV-1a 64 of every actor's index, unit, active/dormant, encounter, squad, team, mode, action, combat status |

The last five are this build's own digests: compared between two traces of this build, left out against an emulator's.
Floats are printed with 9 significant digits, so they read back to the same bits.

## The actors table (`HALO_STATE_TRACE_ACTORS`, kind=actors)

Halo 3 levels: AI behaviour beside the emulator's, a row per AI actor per traced tick, the same CSV rules ("actor" keys the rows; the
tool diffs it like the objects file). This build writes every column; an emulator trace writes what its memory gives
(Halo 3 in Xenia: a local tool, from raw recordings) and leaves the rest empty.

| Column | Meaning |
|---|---|
| `actor`, `unit` | the actor's and its unit's datum (index; the emulator's own numbering) |
| `char` | the unit's tag name, last part (`marine ma1`, `brute captain_major`, Xenia: `brute`) |
| `team` | this engine's team number; an emulator writes `human` / `covenant` by character |
| `x y z body shield dead` | the unit's position and vitality fractions, as the player columns |
| `action combat` | this engine's actor action (actors.h: 3 fight, 4 flee, 5 uncover, 6 guard, 7 search, 9 vehicle, 10 charge) and combat status |
| `target target_dist` | the target prop's unit (-1 none) and its distance |
| `fire` | this build: the actor's fire state; Xenia: rounds its weapon fired since the row before (the weapon's shot counter) |
| `mag heat` | the held weapon's rounds loaded and heat (rounds fired: the drops of one, the rises of the other) |
| `gthrow` | this build: the unit's grenade throw state (0 idle); Xenia: grenades that appeared beside it since the row before |
| `cover flee berserk` | it sought cover in the last second, it flees, it berserks (1/0) |
| `vehicle seat` | its parent object (-1 on foot) and seat |
| `h3_*` | (Xenia only) raw actor fields read by observation, not compared |

`tools/ai_trace_metrics.py ACTORS.csv PLAYER.csv` sums an encounter from either source: each enemy's reaction (first round
after the player's first shot), rounds, bursts (rounds 0.3 s apart or nearer: count, mean length and duration), grenades,
nearest approach; the allies' rounds and distance to the player; the player's hits taken.

On a Halo 2 level the same file holds the Halo 2 AI columns instead (`tick,actor,character,squad,team,x,y,z,speed,
status,beh,action,target,distance,body,shield,fire,unit,crouch`: status on a 0..9 scale, beh the
behaviour name, `h2_ai_spec.inc`), written without `HALO_STATE_TRACE` too, with `HALO_STATE_TRACE_EVENTS=<file>`'s
event rows (`tick,kind,id,other,a,b,c,d,text`). The header is written with the first row, once the game is known.

## The diff tool

    python3 tools/state_trace_diff.py A.csv B.csv                     # ours vs ours: exact
    python3 tools/state_trace_diff.py ours.csv theirs.csv --align auto  # ours vs an emulator: tolerances
    python3 tools/state_trace_diff.py A.csv B.csv --fields x,y,z,body --tol x=0.05 --offset -412 --json out.json

It matches rows by (tick + offset, player) - a trace whose game reverted (a cinematic skip, a checkpoint revert) plays
ticks again, and each pass after a revert is kept apart and matched with the other trace's same pass -, compares every column both traces have, and prints the first differing tick,
player and field (and the other fields that differ on that row), then a per-field summary (rows compared, rows over the
tolerance, largest difference and its tick, first difference). Traces from the same source compare exactly; from different
sources with default tolerances (position 0.01 wu, velocity 0.05 wu/s, angles 0.002 rad, vitality 0.005), without the
digest columns. Exit status 0 = same, 1 = different, 2 = unreadable trace.

## The scripts (`tools/verify/`)

Local harness, configured by environment or `$VERIFY_DIR/verify.env` (`VERIFY_DIR` defaults to the folder holding the
worktree; `MAPS_CE`, `MAPS_H2`, `MAPS_H3`, `XVFB`, `H3_SRC`/`H2_SRC` for the builds). Every run is in its own private
network namespace, with HOME/XDG/Mesa/DXVK caches in its run folder and the log uploader pointed at a dead port. Each
run has its own `config.toml` too (`saves/config.toml` in its run folder, `HALO_CONFIG_PATH`), made with the build's
defaults, or copied from `CONFIG=<file>` for a test that needs its own settings. The one beside the binary is never
read: the game writes its settings back, so a run that changed one (the lobby's bot skill, for one) changed every later
run of that binary, and a replay of the same input parted from its baseline.

| Script | |
|---|---|
| `xvfb.sh start|stop N...` | Xvfb displays (the modes need an OpenGL window; SDL's dummy driver leaves them off) |
| `run.sh MAP SECS NAME [ENV...]` | one run (`GAME=h3|h2`, `ASAN=1`, `DISP=`, `NSPID=` to share another run's namespace, `CONFIG=` its settings) |
| `replay_check.sh determinism|baseline|check SCENARIO...` | record + two replays must agree; keep a baseline; replay a baseline with this build and diff (first tick/field); `check` replays as many ticks as the baseline holds and fails when the row counts differ |
| `sanitize.sh TAG h3|h2 [RUN...]` | the regression games on `build/linux-asan` (`tools/sanitized_build.py --build linux --clean --recover`) |
| `asan_report.py --src ROOT RUNDIR...` | the sanitizer reports, deduplicated by kind and top frames |
| `ubsan.supp` | UBSan suppressions: `function` (the decompiled engine's stdcall / per-type callbacks through generic pointers) and `pointer-overflow` in tag_relocate.c (relocation by an unsigned difference) |

Determinism needs: the bots' path searches in the tick (`HALO_MPBOT_THREAD=0`; on their helper thread a result lands on
any tick), and a campaign recording without the bot input's A press (it skips the opening cinematic, read from the pad,
not from the recorded actions: the scripts record campaign levels with `look:7`).

Scenarios, and what each can and cannot catch (a scenario only catches a change in what it runs):

| Scenario | What runs | Catches | Cannot catch |
|---|---|---|---|
| `h3-guardian` (`-solo`) | Guardian slayer, the scripted bot (+3 bots) | H3 multiplayer movement, weapons, damage between players, bots' AI | campaign AI, vehicles |
| `h3-sierra` | Sierra 117 start, `look:7` | H3 campaign load, scripts, the opening's actors | fights (no shot fired by the player) |
| `h2-lockout` | Lockout slayer, the scripted bot (`bot:7`) | H2 multiplayer movement, weapons, shots and damage on a player, respawns, the level's objects | AI, vehicles, explosions beside cover |
| `h2-01a-cage` | 01a, the player put beside the unpowered zapper cage at tick 300, no input | phantoms (a powered-off device's must not pull), 01a's training scripts | weapons, damage, AI fights |
| `h2-03a` | 03a, intro skipped at L60, the play harness (`@h2run play`) walks the Chief from L90 into e1's first fight (Grunts/Jackals from ~tick 860), no pad input | H2 campaign AI (enemies and Marines), the player's shots, damage both ways, the harness's route choice, scripts, BSP switches | vehicles, explosions beside cover (only if a grenade lands near one), multiplayer |
| `h2-03a-still` | `h2-03a` with the intro skipped: the player stands (`look:7`) | loads, object counts, scripts, the revert path | any AI, weapon or damage rule (no shot, no damage; the actors' digest is constant after row 63) |
| `h2-01b-blast` | 01b, intro skipped at L60, the harness from L90 walks the earlier stand route to 76.80 -32.60 behind the loose trashcan; the bulkhead's two `damage_new` frag blasts (~tick 1178); the can thrown; wave 1 placed; 1700 ticks (the route test ends the game after its stay) | area damage against cover (the trashcan on the line keeps him unhurt - retail's outcome; under `HALO_H2_AOE_SPREAD_OLD=1` or `HALO_H2_AOE_NO_OBJECTS=1` he dies and the trace differs from the blast's tick), crates thrown, wave 1's placement and first moves | multiplayer explosions, partial structure cover, vehicles |

`h2-01b` is retired: its player falls out of the world at tick 564 and no actor lives, so it checks nothing. A scenario run
by the play harness reads no pad: the recording holds no input and every replay runs the same harness, so it checks the
harness's choices with the game's.

A baseline's `build.txt` names the binary that recorded it - path, md5 and commit (`BIN_COMMIT_H2=` / `BIN_COMMIT_H3=`,
else the `README.txt` line next to the binary that carries its md5 - "unknown" when no line does -, else the worktree's
HEAD marked as such) - and every summary names the binary checked. The binary is hashed before each run and after it: a
binary rebuilt during a run fails the run. A baseline recorded again is first copied to `baselines/SCENARIO.old-<time>/`.
