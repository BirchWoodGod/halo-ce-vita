# How CI works

| Workflow | When | What |
|---|---|---|
| PR (`pr.yml`) | every push to a pull request | the 32-bit Linux build and the tests against it, the 64-bit Linux server with its start checks, and the compile flags of every Linux and Android unit. `ci-ok` sums them up |
| Build (`build.yml`) | the nightly, test builds and releases (started by ChupathingyCE/command); pushes to `release-*` and `release/**` branches; any branch by hand | every platform: Linux 32- and 64-bit, Windows 32- and 64-bit, macOS, Android, FreeBSD, the servers (Linux x86, x64 and arm64, their container, Windows x64) |
| iOS (`ios.yml`) | a pull request that changes `port/ios/`; any branch by hand | the iPhone and iPad app and the Apple TV's, unsigned, each `.ipa` kept three days. The port isn't shipped yet, so it's not part of `ci-ok` or the nightly and a red run holds nothing up |
| No runner (`rerun-unacquired.yml`) | when a Build run fails | runs its jobs again, once, when GitHub gave one no runner (macOS at busy hours), so nightlies, test builds and releases don't need a rerun by hand |
| Compile flags (`compile-flags.yml`) | a pull request that changes the build tools (macOS and Windows), a push to `main`, and by hand | holds every unit's compile flags against `tools/compile_flags/` |
| Fuzz (`fuzz.yml`) | every night, and by hand | fuzzes the host's parsers, the Steam readers and the map loader (a bounded run) |
| Server image (`server-image.yml`) | when a release is published, and by hand | pushes the server's container image |
| board status (`board-status.yml`) | issue and pull request events | keeps the Roadmap board's Status in step, and labels a pull request's areas (`.github/labeler.yml`) when it is opened or reopened (not on later pushes) |

## Pull requests

`main` requires `ci-ok`. A pull request's run uses GitHub's Linux runners only, so it never waits on a macOS, Windows or console runner, and `ci-ok` always reports (a failed or canceled job fails it). There is no merge queue: a reviewed pull request with a green `ci-ok` is merged directly. A newer push cancels the run still going.

A pull request isn't built for the other platforms.
 To build every platform for one before merging (a change to the build itself, say), start Build by hand on its branch: `gh workflow run build.yml --ref <branch>`.

GitHub doesn't run a pull request's checks while it has merge conflicts: merge `main` into it first.

### Compile flags

Every pull request's `flags` job checks the module manifest (`python3 tools/modules.py check`: every source listed in `tools/modules.txt`, every listed file there) and holds every Linux and Android unit's compile flags against `tools/compile_flags/` (`python3 tools/compile_flags.py check`: configure.py only, nothing compiled). compile-flags.yml does the same for macOS and Windows when a pull request changes the build tools, for every system when a push to main does (so a baseline two pull requests left stale fails on main, not on the next unrelated pull request), and for every system by hand (`gh workflow run compile-flags.yml --ref <branch>`). A target with a baseline that configure.py didn't write fails with configure.py's reason (most often a toolchain or a download that wasn't there; the Android build tries its downloads three times). A failed check uploads that run's flags (`compile-flags-<system>`): a change meant to change flags commits them, or runs `python3 tools/compile_flags.py update` on each system it touches. [modules.md](modules.md) has the manifest and how to move a file.

## main

Pushes to `main` don't build. The nightly is `main`'s full build: ChupathingyCE/command starts Build on `main`'s head every night that `main` changed, and it builds every platform. A break on another platform shows up at the nightly at worst. When the nightly fails, someone looks into why, and the fix goes in as a new pull request. If it failed only because GitHub gave a job no runner (macOS's runners run short at busy hours), No runner runs those jobs again once.

To build `main` sooner, start Build by hand on it: `gh workflow run build.yml --ref main -f debug=false`.

A nightly, test build or release is built by its own Build run of that exact commit, with debug builds and symbols, and published only when every platform built and passed (ChupathingyCE/command checks each job).

## Which tests run

Only tests that have caught a real break run in CI, and the server start checks in the server jobs. The tests (`.github/actions/linux-tests`) run against the 32-bit Linux build, on every pull request and in every Build:

- `tools/test_console_gates.py`: the console builds calling only what they have;
- `tools/test_linux_port.py`: the network version guard and the platform layer's build checks;
- `tools/test_server_control.py`: the dedicated server's control API;
- `tools/test_delta_docs.py`: the Delta docs against the code;
- `tools/test_host_fuzz.py`: the host's fuzz targets, replaying their saved inputs only;
- `tools/test_ce_client.py`: the Custom Edition client's messages;
- `tools/test_render_device.py`, `tools/test_rd_lower.py`, `tools/test_render_device_calltrace.py` and `tools/test_draw_hash_forms.py`: the renderer interface's contract, the lowering of the game's state to it, the call trace of the files moved onto it, and the draw hash's forms (no maps, no game);
- `tools/test_assert_side_effects.py`: no assert hides a call the game needs;
- `tools/test_clips_vaapi.py`: the clips' VAAPI encoder against a stand-in for libva;
- `tools/test_opensauce_initc.py` and `tools/test_bgfx_backend_order.py`: OpenSauce's init.txt reading and the order bgfx tries its backends in;
- `tools/test_port_config.py`: the settings' table and `config.toml` handling, for every kind of build (it stopped compiling once without anyone seeing).

A new test goes in only when it guards against a break that has really happened and could happen again.

## What isn't in CI

- **Fuzz** runs in CI only. A pull request replays the saved inputs; `fuzz.yml` looks for new crashes every night, on `main`, never on someone else's pull request. Nobody has to run it by hand.
- **Determinism** (`tools/test_determinism.py`, a recorded Blood Gulch game replayed) needs maps. Maps never go into CI, a cache or an artifact, so no CI job runs it. It runs on a machine that has the maps, as part of the safety net below, and a pull request doesn't have to show it.
- **Draw hashes** (`tools/draw_hash.py`) and the renderer gate and picture checks are for changes to the shared renderer core only: [renderer-gate.md](renderer-gate.md). They need maps too, so they run by hand.
- **Pull request text** is a few lines: what changed and how it was tested.

## Shared steps and caches

- The steps the jobs share are composite actions in `.github/actions/`: the Linux toolchain (`apt`), the caches, the Windows toolchain, the server's start checks, the tests and the artifact uploads. Build takes them from its own commit, so a run that builds an older commit (a release branch's) still has them.
- Compile caches (ccache) and downloads are saved by the nightly, at the end of each job that passed, and by a Build run by hand on `main`'s head. Pull requests and other runs only restore them, so every run starts from `main`'s newest. After a run that saved them, the `cache-prune` job deletes `main`'s older cache generations (never the newest) and anything pull requests left behind, which keeps the repository under GitHub's 10 GB cache limit. A nightly, test build or release restores no cache: what gets signed is built from a clean checkout.
- The Linux jobs' Ubuntu packages (clang 22 from apt.llvm.org, the cross compilers, the test tools) are cached the same way, per runner image. With `main`'s cache a job installs them without downloading anything. Without it, apt downloads first, each try with a time limit, and a try that fails starts the next from another Ubuntu mirror. apt.llvm.org's key is checked against the one pinned in `.github/actions/apt/install.sh`.
- Artifacts are kept for three days. A pull request's 32-bit Linux build and 64-bit Linux server can be downloaded from its run to test.
- Tags don't build: releases and nightlies are built before they're tagged.

## The safety net (cleanups)

A big cleanup (dead code taken out, loaders made one, settings merged, text changed, files moved) should change nothing it doesn't mean to. `tools/safety_net.py` checks that on your own machine (macOS or Linux), in one command. It is for cleanups that touch a lot, not something every pull request runs:

    HALO_DATA_ROOT_SCRIPT=~/halo-maps/new-data-root.sh python3 tools/safety_net.py --maps-mcc <MCC>/halo1/maps

It builds the base (where `HEAD` left `origin/main`; `--base` and `--head` take any commits) and the head in a clone of its own under `build/safety-net` (`--work`), and holds the head against the base:

- the `tools/test_*.py` suites CI doesn't run (a test that fails on the base too is listed apart);
- determinism: a Blood Gulch game recorded with the base, replayed with the head, every tick the same (`tools/test_determinism.py`);
- draw hashes of b30's start and a10's first fight, OpenGL and bgfx (`tools/draw_hash.py`);
- a real a10 start and Blood Gulch loaded, with no halt, EXCEPTION or FAILED line the base didn't have;
- content hashes of a few Xbox, Custom Edition and MCC maps, where they are (`tools/content_hashes.py`);
- every compile's flags, paths aside (`ninja -t commands`): a file moved to another folder can change how it compiles.

It prints PASS or FAIL for each, with what differed. The first run against a base takes about 10 minutes on an M-series Mac; a run after that builds, tests and plays only the head (about 4). `--skip draw` or `--renderer gl` cut the slowest part, `--only flags` checks a move in seconds. It can't see what these games and maps don't reach (other levels, network play, menus, consoles), so a cleanup there still needs its own test.
