# How CI works

The Build workflow (`.github/workflows/build.yml`) checks every change in tiers. The `plan` job picks the tier, and `ci-ok` is green when every job that tier needs passed.

| Tier | When | Jobs |
|---|---|---|
| A | every push to a pull request | `linux`, `linux-tests`, `server` (x64), plus each platform whose own files changed |
| B | the merge queue, on `main` with the pull request merged | A plus `linux64`, `windows`, `windows64`, `macos`, `android64`, `freebsd64` |
| C | every push to a release branch, a push to `main` the merge queue didn't pass, `batch/*` pull requests, build plumbing changes | every job: also the x86 and arm64 servers, `server-windows`, `server-container` |
| C (built once) | a push to `main` of a commit whose merge queue run passed | `linux` and `server` (x64) for the caches, plus any platform that run didn't pass or whose cache on `main` is a day old; no tests |
| D | runs started by hand or by the release workflows (nightly, test builds, releases) | every job, plus debug builds and symbols |

`main` requires `ci-ok`. A pull request that passes tier A goes into the merge queue (`gh pr merge --auto --merge`). The queue runs tier B on the merge result, and merges only if `ci-ok` passes again. The queue merges the very commit it built, so `main`'s push doesn't build and test it again: the queue's run is that commit's build (the plan job's log links it). A pull request that changes only documentation still runs tier A, because a test reads `docs/delta/`.

In tier A, the platform jobs for changed files use the same areas as the PR labels (`.github/labeler.yml`):

| Changed files | Extra jobs |
|---|---|
| `port/windows/`, `server/windows/`, `tools/windows_build.py` | `windows`, `windows64`, `server-windows` |
| `port/android/`, `tools/android*` | `android64` |
| `port/macos/`, `port/ios/`, `tools/macos_build.py` | `macos` |
| `port/unix/`, `tools/unix64_build.py` | `freebsd64` |
| `tools/linux64_build.py`, `tools/linux_sysroot.py`, `tools/bgfx-patches/`, the bgfx renderer files | `linux64` |

Build plumbing means `configure.py`, `VERSION`, or `tools/ci_build.py`, `version.py`, `download.py`, `ffmpeg_build.py`, `bgfx_build.py` or `third_party_notices.py`. To build every platform on a branch before then, start Build by hand on it (`gh workflow run build.yml --ref <branch>`). The old `ci: full` label does nothing now.

## Which tests run

Only tests that have caught a real break run in CI, and the server start checks in the server jobs. `linux-tests` runs the same short list on every run, against the `linux` job's build:

- `tools/test_console_gates.py`: the console builds calling only what they have;
- `tools/test_linux_port.py`: the network version guard and the platform layer's build checks;
- `tools/test_server_control.py`: the dedicated server's control API;
- `tools/test_delta_docs.py`: the Delta docs against the code;
- `tools/test_host_fuzz.py`: the host's fuzz targets, replaying their saved inputs only.

A new test goes in only when it guards against a break that has really happened and could happen again.

A nightly, test build or release is published only from a tier D run of that exact commit where every platform built and passed.

## Runs and caches

- A newer push to a pull request or a release branch cancels that branch's run still going. `main` is a queue of one: the run in progress always finishes, and only the newest push waits behind it. Runs started by hand are never canceled.
- Tags don't build: releases and nightlies are built before they're tagged.
- Compile caches (ccache) and downloads are saved only by `main`'s runs (tier C). A platform the push doesn't build keeps its cache until it is a day old; the next push to `main` then builds that platform to refresh it. Pull requests and the merge queue only restore them, so every run starts from `main`'s newest. After each push to `main`, the `cache-prune` job deletes `main`'s older cache generations (never the newest) and anything pull requests left behind, which keeps the repository under GitHub's 10 GB cache limit.
- The Linux jobs' Ubuntu packages (clang 22 from apt.llvm.org, the cross compilers, the test tools) are cached the same way, per runner image. With `main`'s cache a job installs them without downloading anything. Without it, apt downloads first, each try with a time limit, and a try that fails starts the next from another Ubuntu mirror. apt.llvm.org's key is checked against the one pinned in the workflow.
- When GitHub gives a job no runner (macOS's Apple silicon runners run short at busy hours, and such a job is canceled after 15 to 20 minutes in the queue), `.github/workflows/rerun-unacquired.yml` runs that Build's failed jobs again, once. On a pull request or in the merge queue, `ci-ok` passes such a platform job with a warning that names it, so the pull request stays in the queue; `main`'s push then builds that platform. Only a platform job counts (not `linux`, its tests or the x64 server), and only a cancel for no runner: any other cancel or failure still fails.
- Artifacts are kept for three days. A pull request's builds can be downloaded from its run to test.

## Nightly

`fuzz.yml` (Fuzz) runs every night on GitHub's Linux runner, and can be started by hand from the Actions tab. It fuzzes the host's parsers, the Steam readers and the map loader; a crash it finds fails there, on `main`, never on someone else's pull request.
