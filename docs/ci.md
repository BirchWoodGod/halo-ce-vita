# How CI works

| Workflow | When | What |
|---|---|---|
| PR (`pr.yml`) | a pull request that is ready for review, on each push (a draft gets none; marking it ready starts it) | one check: does it build (the 32-bit Linux release build, no tests). `ci-ok` sums it up |
| Build (`build.yml`) | the nightly, test builds and releases (started by a scheduled job); pushes to `release-*` and `release/**` branches; any branch by hand | every platform: Linux 64-bit (and 32-bit, built for the tests only, not released), the Steam Deck's own build (a test build: [steamdeck.md](steamdeck.md)), Windows 64-bit, macOS, Android, FreeBSD, the servers (Linux x86, x64 and arm64, their container, Windows x64) |
| iOS (`ios.yml`) | by hand on any branch | the iPhone and iPad app and the Apple TV's, unsigned, each `.ipa` kept three days. The port isn't shipped yet, so it's not part of the nightly and a red run holds nothing up |
| No runner (`rerun-unacquired.yml`) | when a Build run fails | runs its jobs again, once, when GitHub gave one no runner (macOS at busy hours), so nightlies, test builds and releases don't need a rerun by hand |
| Console gates (`console-gates.yml`) | by hand on any branch | the Wii U build, and the Original Xbox and Xbox 360 builds through their own repositories |
| Compile flags (`compile-flags.yml`) | by hand on any branch | holds every unit's compile flags against `tools/compile_flags/` |
| Fuzz (`fuzz.yml`) | every night, and by hand | fuzzes the host's parsers, the Steam readers and the map loader (a bounded run) |
| Server image (`server-image.yml`) | when a release is published, and by hand | pushes the server's container image |
| board status (`board-status.yml`) | issue and pull request events | keeps the Roadmap board's Status in step, and labels a pull request's areas (`.github/labeler.yml`) when it is opened or reopened (not on later pushes) |

**Where CI runs:** only where something is packaged: the nightly and the release Builds run every platform and the tests. A pull request gets one build check, nothing more. Everything else runs by hand when a change needs it (`gh workflow run <workflow> --ref <branch>`).

## Pull requests

`main` requires `ci-ok`. `ci-ok` needs GitHub's Linux runners only, so it never waits on a macOS, Windows or console runner, and it always reports (a failed or canceled job fails it). The `windows64` job runs on a Windows runner beside it and is not required; a red one shows on the pull request. There is no merge queue: a reviewed pull request with a green `ci-ok` is merged directly. A newer push cancels the run still going.

A pull request isn't built for the other platforms.
 To build every platform for one before merging (a change to the build itself, say), start Build by hand on its branch: `gh workflow run build.yml --ref <branch>`.

GitHub doesn't run a pull request's checks while it has merge conflicts: merge `main` into it first.

### Compile flags

Every pull request's `flags` job checks the module manifest (`python3 tools/modules.py check`: every source listed in `tools/modules.txt`, every listed file there) and holds every Linux and Android unit's compile flags against `tools/compile_flags/` (`python3 tools/compile_flags.py check`: configure.py only, nothing compiled). compile-flags.yml does the same for macOS and Windows when a pull request changes the build tools, for every system when a push to main does (so a baseline two pull requests left stale fails on main, not on the next unrelated pull request), and for every system by hand (`gh workflow run compile-flags.yml --ref <branch>`). A target with a baseline that configure.py didn't write fails with configure.py's reason (most often a toolchain or a download that wasn't there; the Android build tries its downloads three times). A failed check uploads that run's flags (`compile-flags-<system>`): a change meant to change flags commits them, or runs `python3 tools/compile_flags.py update` on each system it touches. [modules.md](modules.md) has the manifest and how to move a file.

### Android parity

`tools/test_android_parity.py` (in the Linux tests) holds the Android app against the desktop builds: a unit or a `-DHALO_*` switch in the Linux, Mac or Windows baselines of `tools/compile_flags/` that Android's lacks, a desktop-only setting in `port_config.c`, or a new `#if` on `HALO_ANDROID` in the shared code fails until it is in the app, or listed with its reason in `tools/android_parity.txt` or `tools/android_gates_reviewed.txt`. [docs/android-parity.md](android-parity.md) is the list for people.

### Console gates

`pr.yml` builds no console, and each console builds the game only in its own repository: on a game bump and in its nightly. Console gates builds them for a pull request that changes what they build, before a bump takes it to them:

- **Wii U:** built in devkitPro's container, as warthog-wiiu builds it (host tests, configure, `ninja wiiu`), with warthog-wiiu's `main` as the port and the pull request as its game. Forks' pull requests get it too.
- **Original Xbox and Xbox 360:** their SDK is only on the self-hosted `xbox-sdk` runner, which never runs a pull request's code. The `sdk` job runs `tools/console_gates.py`, which starts warthog-xbox's and warthog-360's own Build on their `main` with `game-ref` set to the pull request's head, waits for both, and prints one line for each. The Xbox's line also has its image size against warthog-xbox's `baseline/xbox-size.json`, reported only (the bump is where the size is enforced). This needs the `CONSOLE_GATES_TOKEN` secret, a token with Actions read and write on those two repositories. Without it the job says so and passes. A fork's pull request doesn't get this job, because the console repositories only build a commit on one of the game's branches.

By hand, for any branch or commit: `gh workflow run console-gates.yml --ref <branch>`, or `GH_TOKEN=... python3 tools/console_gates.py --game-ref <commit>` from a checkout. To prove a move or an inline interface leaves the Xbox's code the same, use warthog-xbox's `tools/xbox_objcmp.py --base <main> --head <branch>`.

Console gates isn't a required check yet.

## main

Pushes to `main` don't build. The nightly is `main`'s full build: a scheduled job starts Build on `main`'s head every night that `main` changed, and it builds every platform. A break on another platform shows up at the nightly at worst. When the nightly fails, someone looks into why, and the fix goes in as a new pull request. If it failed only because GitHub gave a job no runner (macOS's runners run short at busy hours), No runner runs those jobs again once.

To build `main` sooner, start Build by hand on it: `gh workflow run build.yml --ref main -f debug=false`.

A nightly, test build or release is built by its own Build run of that exact commit, with debug builds and symbols, and published only when every platform built and passed (the release job checks each job).

## Which tests run

The tests (`.github/actions/linux-tests`) run in every Build (the nightly, test builds and releases), against the 32-bit Linux build, beside the server start checks in the server jobs. A pull request gets none.

The list is short on purpose. A test runs in CI when it guards something that can break again without anyone seeing it, and that nothing else would catch before players do:

- **the Legacy wire**, in its own step: `tools/test_legacy_wire.py` (every message's bytes against upstream's table, and a game with OpenCE's 44, 45 and 46 each way over the loopback address: join, play, chat, leave), with `tools/test_opence_wire.py`, `tools/test_opence_join_features.py`, `tools/test_opence_utf8_chat.py` and `tools/test_legacy_table_alias.py`. A real OpenCE build on the maps is the cross-play gate's (the command repository's `crossplay.yml`);
- **the network's numbers and the other wires:** `tools/test_linux_port.py` (the network version guard, and the platform layer's build checks), `tools/test_titles.py` (a title that isn't Halo 1 is never listed or joined by a Halo build), `tools/test_headhunter_rules.py` (OpenCE's mode byte), and the Custom Edition wire: `tools/test_ce_client.py`, `tools/test_ce_joins.py`, `tools/test_gamespy_listing.py`, `tools/test_ce_weapon_sets.py`;
- **Delta:** `tools/test_delta_docs.py` (the docs against the code), `tools/test_titles_registry.py` (titles.h against the registry), `tools/test_delta_appearance.py` (the profile's look as the site has it);
- **the host and the server:** `tools/test_host_datagram_source.py` (a machine's datagrams taken only from its own port), `tools/test_server_control.py` (the control API and web admin page), `tools/test_server_ops.py` (who may run commands);
- **what comes from others:** `tools/test_pinned_fetches.py` (actions and libraries named by commit), `tools/test_console_plain_list_only.py` (plain HTTP for the game list alone), `tools/test_opensauce_initc.py` (nothing fetched writes an `initc.txt`), `tools/test_spv3_known_lua.py` (SPV3's Lua known by SHA-256), `tools/test_spv3_update_page.py` (SPV3's news opens only SPV3's pages), `tools/test_map_share_spv3.py` (map sharing never sends SPV3's files);
- **settings and saves:** `tools/test_port_config.py` (the settings' table and `config.toml` handling for every kind of build), `tools/test_halo2_key_tables.py`, `tools/test_service_record.py`;
- **determinism:** `tools/test_determinism_real_devices.py` (a determinism run reads no real device). The replay itself needs maps (below);
- **builds nobody else checks:** `tools/test_console_gates.py`, `tools/test_console_byte_swap.py` and `tools/test_assert_side_effects.py` (the consoles, which CI doesn't build), `tools/test_render_device.py` (the renderer interface's layouts on every target), `tools/test_android_parity.py` (the Android app against the desktop builds);
- **Halo 2 and Halo 3 in the shared code:** `tools/test_halo2_mode.py` (the mode compiled in only with `HALO_HALO2`), `tools/test_halo2_hooks_reviewed.py` (every Halo 2 hook in Halo 1's code asks the mode).

The other `tools/test_*.py` files are the tests of single fixes and features: each was written for a bug that is fixed, or a feature whose code has settled. They stay in the tree and still run by hand (`python3 -m pytest -q tools/test_<name>.py`), and `tools/safety_net.py` runs every one CI doesn't. Run the ones near a change before you send it. Some that left the list on 12-30 and where they run now:

- `tools/test_host_fuzz.py`: `fuzz.yml` replays its saved inputs every night before it fuzzes, so the Build doesn't do it again;
- `tools/test_render_device_calltrace.py`, `tools/test_rd_lower.py`, `tools/test_draw_hash_forms.py`: the renderer gate's, run when a file moves onto the renderer interface ([renderer-gate.md](renderer-gate.md));
- `tools/test_tag_swap_tables_current.py`: it needs a console build and the maps, so in CI it only skipped.

A test goes on the list only when it guards something in the list above, or a break that has happened twice. A test for one fix stays off it.

## What isn't in CI

- **Fuzz** runs in `fuzz.yml` only: every night, on `main`, it replays each target's saved inputs and then looks for new crashes, never on someone else's pull request. Nobody has to run it by hand.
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

    HALO_DATA_ROOT_SCRIPT=path/to/your-data-root.sh python3 tools/safety_net.py --maps-mcc <MCC>/halo1/maps

It builds the base (where `HEAD` left `origin/main`; `--base` and `--head` take any commits) and the head in a clone of its own under `build/safety-net` (`--work`), and holds the head against the base:

- the `tools/test_*.py` suites CI doesn't run (a test that fails on the base too is listed apart);
- determinism: a Blood Gulch game recorded with the base, replayed with the head, every tick the same (`tools/test_determinism.py`);
- draw hashes of b30's start and a10's first fight, OpenGL and bgfx (`tools/draw_hash.py`);
- a real a10 start and Blood Gulch loaded, with no halt, EXCEPTION or FAILED line the base didn't have;
- content hashes of a few Xbox, Custom Edition and MCC maps, where they are (`tools/content_hashes.py`);
- every compile's flags, paths aside (`ninja -t commands`): a file moved to another folder can change how it compiles.

It prints PASS or FAIL for each, with what differed. The first run against a base takes about 10 minutes on an M-series Mac; a run after that builds, tests and plays only the head (about 4). `--skip draw` or `--renderer gl` cut the slowest part, `--only flags` checks a move in seconds. It can't see what these games and maps don't reach (other levels, network play, menus, consoles), so a cleanup there still needs its own test.
