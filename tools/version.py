"""ChupathingyCE's version, for the builds (tools/linux_build.py,
windows_build.py, macos_build.py; port/android/app/build.gradle reads the
same):

  - VERSION, in the repository's root, is the version being made (0.9.3a).
  - A release is built by GitHub Actions from its tag, v<VERSION>
    (tools/ci_build.py gives HALO_VERSION, and HALO_RELEASE_BUILD=1, the
    only builds whose self-updater looks for newer releases).
  - Other builds of the workflow are nightlies, <VERSION>-nightly.<serial>,
    and test builds, <VERSION>-testing.<serial> (the serial the UTC time the
    build was made, 202611101530); a build anywhere else is <VERSION>-dev.
  - A nightly's and a test build's self-updater looks for updates on its
    channel (HALO_UPDATE_CHANNEL: update_channel), as a release's does on
    the release channel.
  - Each build also records its channel (release, nightly, dev or custom)
    and its commit (HALO_COMMIT, else git's; "unknown" without either), for
    its logs (port/linux/src/build_identity.c). A build of changes not yet
    committed shows its commit with a "+" (commit_changed).
"""

import functools
import os
import re
import subprocess
from pathlib import Path
from typing import List, Tuple

ROOT = Path(__file__).resolve().parent.parent


def base_version() -> str:
    """VERSION's"""
    return (ROOT / "VERSION").read_text(encoding="utf-8").strip()


def version() -> str:
    """this build's"""
    return os.environ.get("HALO_VERSION") or f"{base_version()}-dev"


def release_build() -> bool:
    """whether this build is a release's (and so looks for newer ones)"""
    return os.environ.get("HALO_RELEASE_BUILD") == "1"


# a nightly's or a test build's version: <VERSION>-nightly.<serial>,
# <VERSION>-testing.<serial>, in the one version grammar
# (port/linux/src/update_manifest.h; the command repository's signing.py),
# the serial the UTC time it was built, YYYYMMDDHHMM
PRERELEASE_VERSION = re.compile(
    r"^\d{1,9}\.\d{1,9}\.\d{1,9}[a-z]{0,15}-(testing|nightly)\.((\d{4})(\d{2})(\d{2})(\d{2})(\d{2}))$")


def serial_valid(match) -> bool:
    """the serial's time: 2026 to 2099, each field in its range"""
    year, month, day, hour, minute = (int(match.group(index)) for index in range(3, 8))
    return 2026 <= year <= 2099 and 1 <= month <= 12 and 1 <= day <= 31 and hour <= 23 and minute <= 59


def update_channel() -> str:
    """the update channel of a nightly ("nightly") or a test build
    ("testing"), whose self-updater looks for updates there; "" for any
    other build (a release's looks on the release channel, HALO_RELEASE_BUILD)"""
    if release_build():
        return ""
    match = PRERELEASE_VERSION.match(version())
    return match.group(1) if match and serial_valid(match) else ""


def channel() -> str:
    """this build's channel: a release's, a nightly, a test build, a -dev
    build (anywhere but a release workflow), or custom (another version
    given by hand)"""
    if release_build():
        return "release"
    if update_channel():
        return update_channel()
    if "-nightly" in version():
        return "nightly"
    if version().endswith("-dev"):
        return "dev"
    return "custom"


# a bgfx tester build's version: <VERSION>-bgfx.<n>, made by hand from the
# bgfx-testing branch for the bgfx testers (0.9.3-bgfx.1). It is a custom
# build (no update channel), and it draws with bgfx by default and logs the
# renderer's numbers (HALO_BGFX_TESTER: port/linux/src/port_config.c)
BGFX_TESTER_VERSION = re.compile(r"^\d{1,9}\.\d{1,9}\.\d{1,9}[a-z]{0,15}-bgfx\.\d{1,9}$")


def bgfx_tester() -> bool:
    """whether this build is a bgfx tester build (never a release's)"""
    return not release_build() and BGFX_TESTER_VERSION.match(version()) is not None


def _git(*arguments: str) -> str:
    try:
        return subprocess.run(["git", "-C", str(ROOT), *arguments], capture_output=True, text=True,
                              check=True, timeout=10).stdout.strip()
    except (OSError, subprocess.SubprocessError):
        return ""


@functools.lru_cache(maxsize=None)
def commit() -> str:
    """this build's commit, short (8 digits): HALO_COMMIT, else the
    checkout's; "unknown" without git"""
    return os.environ.get("HALO_COMMIT") or _git("rev-parse", "--short=8", "HEAD") or "unknown"


@functools.lru_cache(maxsize=None)
def commit_changed() -> bool:
    """whether the checkout's tracked files differ from its commit (a build
    of changes not committed yet, its commit shown with a "+"); never with
    HALO_COMMIT"""
    if os.environ.get("HALO_COMMIT"):
        return False
    return bool(_git("status", "--porcelain", "--untracked-files=no"))


def commit_inputs() -> List[Path]:
    """what changes with the checkout's commit (its HEAD's log) or with the
    changes staged on it (its index), for build.ninja to be configured
    again, and the commit recorded again"""
    if os.environ.get("HALO_COMMIT"):
        return []
    paths = []
    for name in ("logs/HEAD", "index"):
        found = _git("rev-parse", "--git-path", name)
        if not found:
            continue
        path = Path(found) if Path(found).is_absolute() else ROOT / found
        if path.is_file():
            paths.append(path)
    return paths


# a GitHub repository's name, owner/name
# (fullmatch: a "$" would let a trailing newline through)
REPOSITORY = re.compile(r"[A-Za-z0-9-]{1,39}/[A-Za-z0-9._-]{1,100}")


def update_repository() -> str:
    """the GitHub repository whose releases this build updates from, when it
    is not the game's own: HALO_UPDATE_REPOSITORY (owner/name), which
    Chupathingy32's workflows give its 32-bit Windows and Linux builds; ""
    for the game's releases. Its releases are signed with the game's keys"""
    repository = os.environ.get("HALO_UPDATE_REPOSITORY", "")
    if not repository:
        return ""
    if not REPOSITORY.fullmatch(repository) or repository.split("/")[1] in (".", ".."):
        raise ValueError(f"HALO_UPDATE_REPOSITORY is not a GitHub repository's owner/name: {repository!r}")
    return repository


def _version_sources() -> Tuple[str, ...]:
    try:
        from .modules import manifest
    except ImportError:  # (run as a script, or imported as a top-level module)
        from modules import manifest  # type: ignore
    return manifest().names("version")


# the sources given the version's defines (identity_defines): the
# self-updater, the build's identity for the logs, and the settings
# (update.channel's default is the build's update channel). Their file
# names, from the module manifest's version tag (tools/modules.txt), for
# the builds that test a name (the console ports')
VERSION_SOURCES = _version_sources()


def identity_defines() -> str:
    """the defines of the build's identity (port/linux/src/build_identity.c),
    escaped as the builds' updater_defines are"""
    defines = f'-DHALO_CHANNEL=\\"{channel()}\\" -DHALO_COMMIT=\\"{commit()}\\"'
    if commit_changed():
        defines += " -DHALO_COMMIT_CHANGED=1"
    if update_channel():
        defines += f' -DHALO_UPDATE_CHANNEL=\\"{update_channel()}\\"'
    if update_repository():
        defines += f' -DHALO_UPDATE_REPOSITORY=\\"{update_repository()}\\"'
    return defines


def resource_version() -> Tuple[str, str]:
    """this build's version for a Windows executable's version information
    (port/windows/halo.rc): its four numbers (major, minor, patch, and the
    release's letter as a number, a being 1: 0.7.5c is 0,7,5,3) and its text"""
    match = re.match(r"(\d+)\.(\d+)\.(\d+)([a-z]?)", version())
    if not match:
        return "0,0,0,0", version()
    major, minor, patch, letter = match.groups()
    build = ord(letter) - ord("a") + 1 if letter else 0
    return f"{major},{minor},{patch},{build}", version()
