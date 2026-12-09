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
(xemu for Halo 2, Xenia for Halo 3), so the same diff tool compares them.

```
# chupa-state-trace 1
# source=chupathingy          (or xemu, xenia, ...: who wrote it)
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
- `tick`: the game's tick (30 a second). An emulator trace uses the game's own tick counter (Halo 2 on the Xbox: the u32 at
  guest phys `0x02d498f0`, the last field of the game-time globals - short 1, short 30, float 1/30, ticks - checked by
  gravity in gameplay round 2; round 1's `0x0365870c` / 2 does not move on every map); line two traces up with the diff tool's `--offset` or `--align auto`.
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

## The diff tool

    python3 tools/state_trace_diff.py A.csv B.csv                     # ours vs ours: exact
    python3 tools/state_trace_diff.py ours.csv xemu.csv --align auto  # ours vs an emulator: tolerances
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
network namespace, with HOME/XDG/Mesa/DXVK caches in its run folder and the log uploader pointed at a dead port.

| Script | |
|---|---|
| `xvfb.sh start|stop N...` | Xvfb displays (the modes need an OpenGL window; SDL's dummy driver leaves them off) |
| `run.sh MAP SECS NAME [ENV...]` | one run (`GAME=h3|h2`, `ASAN=1`, `DISP=`, `NSPID=` to share another run's namespace) |
| `replay_check.sh determinism|baseline|check SCENARIO...` | record + two replays must agree; keep a baseline; replay a baseline with this build and diff (first tick/field); `check` replays as many ticks as the baseline holds and fails when the row counts differ |
| `sanitize.sh TAG h3|h2 [RUN...]` | the regression games on `build/linux-asan` (`tools/sanitized_build.py --build linux --clean --recover`) |
| `asan_report.py --src ROOT RUNDIR...` | the sanitizer reports, deduplicated by kind and top frames |
| `ubsan.supp` | UBSan suppressions: `function` (the decompiled engine's stdcall / per-type callbacks through generic pointers) and `pointer-overflow` in tag_relocate.c (relocation by an unsigned difference) |

Determinism needs: the bots' path searches in the tick (`HALO_MPBOT_THREAD=0`; on their helper thread a result lands on
any tick), and a campaign recording without the bot input's A press (it skips the opening cinematic, read from the pad,
not from the recorded actions: the scripts record campaign levels with `look:7`).

Scenarios: `h3-guardian`, `h3-guardian-solo`, `h3-sierra`; `h2-lockout` (Lockout slayer, the scripted bot), `h2-01a-cage`
(01a, the player put beside the unpowered zapper cage, no input), `h2-03a` (03a, its intro cinematic skipped by a test
command at the same tick in the recording and every replay, then the scripted landing among live Marines; `look:7`).
`h2-01b` is retired: its player falls out of the world at tick 564 and no actor lives, so it checks nothing.

A baseline's `build.txt` names the binary that recorded it - path, md5 and commit (`BIN_COMMIT=`, else the
`README.txt` line `NAME md5 commit ...` next to the binary, else the worktree's HEAD marked as such) - and every
summary names the binary checked. A baseline recorded again is first copied to `baselines/SCENARIO.old-<time>/`.
