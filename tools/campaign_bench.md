# Solo campaign benchmarks

Use a trusted checkpoint from the same game build and Xbox map revision.
The tool checks a solo save’s name, difficulty and checksum. The game still
checks its allocation layout and map checksum. A save contains game memory.
Keep it private and follow the [game file rules](../CONTRIBUTING.md#game-files).
Use an absolute path to the executable if running from a different directory.

## Record

```sh
python3 tools/bench.py --binary "$GAME" --maps "$MAPS" --renderer bgfx \
    --campaign b40 --checkpoint "$SAVE" --record take1
```

Play with a controller or keyboard and mouse. Quit normally to finish.
The first checkpoint revert, level reload or discontinuous tick ends the
recording. Add `--ticks 900` for at most 30 seconds of simulation. Use a new
directory each time. Keep its original `savegame.bin` and `inputs.bin`
together. The bundle also has per-tick hashes, player positions and metadata.
Each launch gets its own data, configuration and save folders under `--work`.
The original save and existing bundles are left alone. Checkpoints the game
writes during a recording go to the staged copy in the run's own save
folder, so the bundle's `savegame.bin` stays the one the segment started
from.

## Replay

```sh
python3 tools/bench.py --binary "$BASE" --binary "$CHANGE" --maps "$MAPS" \
    --campaign b40 --checkpoint take1/savegame.bin --inputs take1/inputs.bin \
    --renderer bgfx --runs 5 --cooldown 60 --json frames.json
```

For graphics comparisons, include replay camera support in **both** builds.
The tool requests `HALO_REPLAY_CAMERA=1` and checks the game log. Without that
support use `--no-replay-camera` only to diagnose loading or simulation.
The recording supplies the duration. Use `--ticks` for a shorter prefix or
`--warmup` to skip initial ticks (default zero). Both are relative to the
checkpoint. The launch order reverses each round. The cooldown in seconds
applies even before the first launch. For example, add `--size 1920x1080`
and `--env HALO_ANTI_ALIASING=ssaa2x` to change the rendering workload.

A tutorial’s A press is outside the action recording. If it pauses the game,
inspect the repeated relative tick in frames.txt and use `--dismiss-at-tick N`
to send A once only if that tick stalls. The wait affects frame times.
Use a segment without a prompt for measurements. Replay checks tick continuity,
not identical outcomes. Compare hashes.txt and positions.txt across runs
before interpreting frame times. A different game state may change the work
even when the camera path looks right.
