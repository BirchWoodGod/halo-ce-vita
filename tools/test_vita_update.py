"""The Vita app's self-updater (port/vita/update/vita_update_core.c) on a PC.

The core and its plain HTTP are compiled into a small program (port/vita/tests/update_test.c) as a 64-bit and a 32-bit
build - the Vita is 32-bit -, with a key made for the test run in place of the app's. A folder stands in for the memory
card and tools/vita_update_feed.py for the GitHub Releases API, on 127.0.0.1 only: nothing here asks the internet.

    python3 -m pytest tools/test_vita_update.py

Each test hashes the card's map, made-level and save folders and the installed app's files before and after, and reads
the list of every path the core handed its port: none may lie outside the update folder and the slot folder (a file of
the installed app's is asked for by its name alone, and only read)."""
import hashlib
import json
import os
import shutil
import socket
import subprocess
import sys
import time
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
GAME = ROOT / "chupathingyce"
VITA = ROOT / "port" / "vita"
sys.path.insert(0, str(ROOT / "tools"))
import vita_update_sign  # noqa: E402

REPOSITORY = "someone/warthog-test"
APP = "WRTD00001"
SOURCES = [VITA / "tests" / "update_test.c", VITA / "update" / "vita_update_core.c", VITA / "update" / "vita_update_http.c",
           GAME / "port/linux/src/update_signature.c", GAME / "port/common/content/game/content_sha256.c",
           GAME / "port/third_party/monocypher/monocypher.c", GAME / "port/third_party/monocypher/monocypher-ed25519.c"]
INCLUDES = [VITA / "update", VITA / "include", GAME / "port/linux/src", GAME / "port/linux/game",
            GAME / "port/third_party/monocypher"]
KEYS_HEADER = """static const unsigned char update_public_keys[][32] =
{
%s
};
"""


def compiler():
    return shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")


def build(work: Path, bits: int, keys: str, public: bytes = b""):
    """the test program: keys "run" (the key made for this run), "test" (the app's own test key) or "none" (a release
    build before its key is set)"""
    binary = work / f"update_test_{keys}_{bits}"
    if binary.exists():
        return binary
    command = [compiler(), f"-m{bits}", "-O1", "-g", "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter",
               '-DHALO_PORT_UPDATE_API="test"']
    if keys == "run":
        folder = work / "keys-header"
        folder.mkdir(exist_ok=True)
        (folder / "halo_port_update_keys.h").write_text(KEYS_HEADER % vita_update_sign.public_lines(public))
        command += [f"-I{folder}", "-DVITA_UPDATE_TEST"]
    elif keys == "test":
        command += ["-DVITA_UPDATE_TEST"]
    command += [f"-I{path}" for path in INCLUDES] + [str(path) for path in SOURCES] + ["-o", str(binary)]
    done = subprocess.run(command, capture_output=True, text=True)
    if done.returncode:
        if bits == 32 and "-Werror" not in done.stderr and ("cannot find" in done.stderr or "bits/" in done.stderr):
            return None
        raise AssertionError(done.stderr[-3000:])
    return binary


@pytest.fixture(scope="session")
def built(tmp_path_factory):
    work = tmp_path_factory.mktemp("build")
    key = work / "run-key.pem"
    vita_update_sign.run(["genpkey", "-algorithm", "ed25519", "-out", str(key)])
    public = vita_update_sign.public_bytes(key)
    programs = {(bits, keys): build(work, bits, keys, public) for bits in (64, 32) for keys in ("run", "test", "none")}
    assert programs[(64, "run")]
    return {"key": key, "programs": programs}


def tree_hash(folder: Path) -> str:
    digest = hashlib.sha256()
    for path in sorted(folder.rglob("*")):
        relative = path.relative_to(folder)
        if relative.parts[0] == "update" or relative.parts[0].startswith("saves-backup-"):
            continue
        digest.update(str(relative).encode())
        if path.is_file():
            digest.update(path.read_bytes())
            digest.update(str(path.stat().st_mtime_ns).encode())
    return digest.hexdigest()


class World:
    def __init__(self, tmp_path: Path, built, bits: int, keys: str = "run"):
        self.program = built["programs"][(bits, keys)]
        if not self.program:
            pytest.skip("no 32-bit compiler here")
        self.key = built["key"]
        self.card = tmp_path / "card"
        self.update = self.card / "data" / "update"
        self.slots = self.card / "app" / "update"
        self.feed = tmp_path / "feed"
        self.audit = tmp_path / "audit.txt"
        self.feed.mkdir(parents=True)
        # (the installed app: never written)
        (self.card / "app").mkdir(parents=True)
        (self.card / "app" / "eboot.bin").write_bytes(b"the installed program")
        (self.card / "app" / "shaders.pak").write_bytes(b"the installed shaders")
        for name, size in (("maps/bloodgulch.map", 70000), ("maps/ui.map", 9000), ("maps_halo2_xbox/lockout.map", 30000),
                           ("vitamaps/halo3/guardian/guardian.h3level", 50000), ("vitamaps/halo3/guardian/delta.idx", 700),
                           ("saves/z/profile.sav", 4000), ("config.toml", 300)):
            path = self.card / "data" / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(hashlib.sha256(name.encode()).digest() * (size // 32))
        self.before = tree_hash(self.card / "data") + tree_hash(self.card / "app")
        self.releases = []
        self.state = {}
        self.write()
        with socket.socket() as probe:
            probe.bind(("127.0.0.1", 0))
            self.port = probe.getsockname()[1]
        self.server = subprocess.Popen([sys.executable, str(ROOT / "tools" / "vita_update_feed.py"), str(self.feed),
                                        str(self.port)])
        for _ in range(100):
            try:
                socket.create_connection(("127.0.0.1", self.port), 0.2).close()
                break
            except OSError:
                time.sleep(0.05)
        self.api = f"http://127.0.0.1:{self.port}"

    def close(self):
        self.server.kill()
        self.server.wait()
        # the maps, made levels, saves and settings are as they were, and no path was outside the update folder
        # and so is the installed app; no path was outside the update folder and the slot folder
        assert tree_hash(self.card / "data") + tree_hash(self.card / "app") == self.before
        if self.audit.exists():
            for line in self.audit.read_text().splitlines():
                call, path = line.split(" ", 1)
                assert ".." not in path
                if call == "installed":
                    # (a file of the installed app's, read by its name alone)
                    assert "/" not in path and not path.startswith("."), line
                    continue
                if call == "backup":
                    # (the saves' copy: only ever inside a saves-backup-... folder beside the saves)
                    assert path.startswith(str(self.card / "data" / "saves-backup-")), line
                    continue
                assert any(path == str(root) or path.startswith(str(root) + "/") for root in (self.update, self.slots)), line

    def write(self):
        (self.feed / "releases.json").write_text(json.dumps(self.releases))
        (self.feed / "state.json").write_text(json.dumps(self.state))

    def switch(self, **state):
        self.state = state
        self.write()

    def release(self, build, files=None, channel="stable", app=APP, minimum_updater=1, key=None, text=None, draft=False,
                prerelease=None, save_format=0):
        """a release made as the maintainer makes one (tools/vita_update_sign.py make), newest first in the feed"""
        files = files or {"eboot.bin": payload(build, 300000), "shaders.pak": payload(build + 1000, 40000)}
        source = self.feed / f"src{build}"
        source.mkdir(exist_ok=True)
        for name, data in files.items():
            (source / name).write_bytes(data)
        folder = self.feed / f"b{build}"
        arguments = ["make", "--key", str(key or self.key), "--out", str(folder), "--app", app, "--build", str(build),
                     "--version", f"0.9.3 (build {build})", "--channel", channel, "--minimum-updater", str(minimum_updater),
                     "--save-format", str(save_format),
                     *[f"{name}={source / name}" for name in files]]
        sys.argv = ["vita_update_sign.py", *arguments]
        assert vita_update_sign.main() == 0
        if text is not None:
            # (a list written by hand, signed with the same key)
            (folder / vita_update_sign.LIST_NAME).write_bytes(text)
            signature = vita_update_sign.sign_bytes(key or self.key, text, folder)
            (folder / (vita_update_sign.LIST_NAME + ".sig")).write_text(signature.hex() + "\n")
        tag = f"vita-b{build}" + ("" if channel == "stable" else f"-{channel}")
        self.releases.insert(0, {"tag": tag, "prerelease": channel != "stable" if prerelease is None else prerelease,
                                 "draft": draft, "dir": f"b{build}"})
        self.write()
        return files

    def run(self, *arguments, die=None, free=None, now=None, code=0):
        environment = dict(os.environ, UPDATE_TEST_AUDIT=str(self.audit))
        if die:
            environment["UPDATE_TEST_DIE"] = die
        if free is not None:
            environment["UPDATE_TEST_FREE"] = str(free)
        if now is not None:
            environment["UPDATE_TEST_NOW"] = str(now)
        done = subprocess.run([str(self.program), str(self.card), *[str(a) for a in arguments]], capture_output=True,
                              text=True, env=environment)
        assert done.returncode == code, (done.returncode, done.stdout, done.stderr)
        self.log = done.stderr
        return done.stdout.strip()

    def feed_run(self, command, build, channel="stable", manual=False, **more):
        out = self.run(command, build, channel, self.api, REPOSITORY, *(["manual"] if manual else []), **more)
        words = out.split()
        return {"result": words[0], "build": int(words[2]), "requests": int(words[words.index("requests") + 1]),
                "reused": int(words[words.index("reused") + 1]),
                "line": out.split(" line ", 1)[1] if " line " in out else "", "text": out} if words else {}

    def check(self, build, **more):
        return self.feed_run("check", build, **more)

    def download(self, build, **more):
        return self.feed_run("download", build, **more)

    def boot(self, build, save_format=1, full=False, **more):
        out = self.run("boot", build, save_format, **more)
        words = out.split()
        if not words:
            return {}
        boot = {"action": words[0], "path": words[2], "from_slot": int(words[4]), "rolled_back": int(words[6]),
                "rolled_back_build": int(words[8]), "first_start": int(words[10])}
        if full:
            boot.update(backup_made=int(words[12]), backup_failed=int(words[14]), backup=words[16],
                        why=out.split(" why ", 1)[1])
        return boot

    def ok(self, build):
        return int(self.run("ok", build).split()[1])

    def describe(self):
        return self.run("describe")

    def requests(self):
        log = self.feed / "requests.log"
        return log.read_text().splitlines() if log.exists() else []

    def install(self, base, build, **release):
        """build released, found, downloaded, started from the installed program base and kept"""
        files = self.release(build, **release)
        assert self.check(base)["result"] == "newer"
        assert self.download(base)["result"] == "ready"
        assert self.boot(base)["action"] == "chain"
        assert self.boot(build)["from_slot"] == 1
        assert self.ok(build) == 1
        return files


def payload(seed: int, size: int) -> bytes:
    out = bytearray()
    block = hashlib.sha256(str(seed).encode()).digest()
    while len(out) < size:
        block = hashlib.sha256(block).digest()
        out += block
    return bytes(out[:size])


@pytest.fixture(params=[64, 32])
def world(request, tmp_path, built):
    made = World(tmp_path, built, request.param)
    yield made
    made.close()


def test_no_update_and_one_request_a_launch(world):
    # (a feed with no release at all answers 404)
    assert world.check(5)["result"] == "latest"
    world.release(5)
    first = world.check(5)
    # the release is new to this card: the feed, its list and the list's signature
    assert (first["result"], first["requests"]) == ("latest", 3)
    before = len(world.requests())
    for _ in range(3):
        again = world.check(5)
        assert (again["result"], again["requests"]) == ("latest", 1)
    lines = world.requests()[before:]
    assert len(lines) == 3 and all("releases/latest -> 304" in line and "inm=W/" in line for line in lines)
    assert world.boot(5)["action"] == "continue"
    assert not world.slots.exists()


def test_update_taken_started_and_kept(world):
    files = world.release(6)
    found = world.check(5)
    assert (found["result"], found["build"]) == ("newer", 6) and "0.9.3 (build 6) is out" in found["line"]
    assert world.boot(5)["action"] == "continue"
    got = world.download(5)
    assert got["result"] == "ready" and got["requests"] == 2
    assert world.check(5)["result"] == "ready"
    for name, data in files.items():
        assert (world.slots / "a" / name).read_bytes() == data
    # the next launch: the installed program checks the slot and starts its program; that one is on trial
    boot = world.boot(5)
    assert boot["action"] == "chain" and boot["path"] == str(world.slots / "a" / "eboot.bin")
    assert "(trial)" in world.describe() and "trial_starts 1" in world.describe()
    new = world.boot(6)
    assert (new["action"], new["from_slot"], new["first_start"]) == ("continue", 1, 1)
    assert world.ok(6) == 1 and world.ok(6) == 0
    assert "(trial)" not in world.describe()
    # later launches: the slot's program again, the journal not written
    sequence = world.describe().split()[1]
    for _ in range(2):
        assert world.boot(5)["action"] == "chain"
        assert world.boot(6)["first_start"] == 0
    assert world.describe().split()[1] == sequence
    assert world.check(6)["result"] == "latest"
    # the next update goes into the other slot, and the one before stays to go back to
    world.release(7)
    assert world.check(6)["result"] == "newer" and world.download(6)["result"] == "ready"
    assert (world.slots / "a" / "eboot.bin").exists() and (world.slots / "b" / "eboot.bin").exists()
    assert world.boot(5)["path"].endswith("/b/eboot.bin")
    assert "previous a" in world.describe()


def test_declined(world):
    world.release(6)
    assert world.check(5)["result"] == "newer"
    world.feed_run("decline", 5)
    declined = world.check(5)
    assert declined["result"] == "latest" and "waiting in Settings" in declined["line"]
    assert world.feed_run("offer", 5)["result"] == "latest"
    # asked for by hand, it is offered again; and a newer release is asked about again
    assert world.feed_run("offer", 5, manual=True)["result"] == "newer"
    assert world.check(5, manual=True)["result"] == "newer"
    assert world.boot(5)["action"] == "continue" and not (world.slots / "a").exists()
    world.release(7)
    assert world.check(5)["result"] == "newer"


def test_cut_download_goes_on(world):
    files = world.release(6)
    assert world.check(5)["result"] == "newer"
    world.switch(cut_after=100000)
    cut = world.download(5)
    assert cut["result"] == "interrupted"
    assert (world.slots / "a" / "eboot.bin.part").stat().st_size == 100000
    assert world.boot(5)["action"] == "continue"
    # cut again, further on; then the rest
    world.switch(cut_after=50000)
    assert world.download(5)["result"] == "interrupted"
    assert (world.slots / "a" / "eboot.bin.part").stat().st_size == 150000
    world.switch()
    before = len(world.requests())
    assert world.download(5)["result"] == "ready"
    asked = world.requests()[before:]
    assert "eboot.bin -> 206 range=bytes=150000-" in asked[0]
    assert (world.slots / "a" / "eboot.bin").read_bytes() == files["eboot.bin"]
    assert not (world.slots / "a" / "eboot.bin.part").exists()
    assert world.boot(5)["action"] == "chain"


def test_cut_download_server_without_ranges(world):
    files = world.release(6)
    assert world.check(5)["result"] == "newer"
    world.switch(cut_after=100000)
    assert world.download(5)["result"] == "interrupted"
    world.switch(no_range=True, redirect=True, chunked=True)
    assert world.check(5, manual=True)["result"] == "newer"
    assert world.download(5)["result"] == "ready"
    assert (world.slots / "a" / "eboot.bin").read_bytes() == files["eboot.bin"]


def test_bad_hash_refused(world):
    world.release(6)
    assert world.check(5)["result"] == "newer"
    world.switch(bad_hash=True)
    bad = world.download(5)
    assert bad["result"] == "refused" and "does not match" in bad["line"]
    assert not (world.slots / "a" / "eboot.bin").exists() and not (world.slots / "a" / "eboot.bin.part").exists()
    assert world.boot(5)["action"] == "continue"
    assert "(filling)" in world.describe()
    # a file changed on the card after its download is caught when the slot is to start
    world.switch()
    assert world.download(5)["result"] == "ready"
    data = bytearray((world.slots / "a" / "shaders.pak").read_bytes())
    data[100] ^= 1
    (world.slots / "a" / "shaders.pak").write_bytes(data)
    assert world.boot(5)["action"] == "continue"
    assert "active -" in world.describe() and "staged -" in world.describe()


def test_bad_signature_refused(world, built, tmp_path):
    world.release(6)
    world.switch(bad_signature=True)
    refused = world.check(5)
    assert refused["result"] == "refused" and "signature" in refused["line"]
    assert not (world.update / "offer.json").exists()
    assert world.feed_run("download", 5)["result"] == "latest"
    # not asked for again at every launch; asked by hand it is, and the good signature is then taken
    quiet = world.check(5)
    assert (quiet["result"], quiet["requests"]) == ("refused", 1)
    world.switch()
    assert world.check(5, manual=True)["result"] == "newer"
    # a list signed with another key
    other = tmp_path / "other.pem"
    vita_update_sign.run(["genpkey", "-algorithm", "ed25519", "-out", str(other)])
    world.release(7, key=other)
    assert world.check(5, manual=True)["result"] == "refused"
    assert world.boot(5)["action"] == "continue"


def test_the_apps_test_key_and_a_build_with_no_key(tmp_path, built):
    # the run's key is not the app's test key: a build with the app's test key refuses its lists, and a build with
    # no key (a release before its key is set) never asks at all
    for keys, expected, requests in (("test", "refused", 3), ("none", "no-key", 0)):
        world = World(tmp_path / keys, built, 64, keys)
        world.release(6)
        result = world.check(5, manual=True)
        assert (result["result"], result["requests"]) == (expected, requests)
        assert world.download(5)["result"] in ("latest", "no-key", "refused")
        assert world.boot(5)["action"] == "continue"
        world.close()


@pytest.mark.parametrize("point", ["boot-before-commit", "boot-after-commit"])
def test_killed_at_the_swap(world, point):
    world.release(6)
    assert world.check(5)["result"] == "newer" and world.download(5)["result"] == "ready"
    world.run("boot", 5, die=point, code=77)
    described = world.describe()
    if point == "boot-before-commit":
        # nothing changed: the old program is what starts, and the next launch does the step again
        assert "active -" in described and "staged a (ready)" in described
    else:
        assert "active a (trial)" in described and "staged -" in described
    assert world.boot(5)["action"] == "chain"
    assert world.boot(6)["from_slot"] == 1 and world.ok(6) == 1


def test_killed_while_downloading_and_torn_journal(world):
    files = world.release(6)
    assert world.check(5)["result"] == "newer"
    world.run("download", 5, "stable", world.api, REPOSITORY, die="download-after-file:1", code=77)
    assert world.boot(5)["action"] == "continue"
    world.run("download", 5, "stable", world.api, REPOSITORY, die="download-before-ready", code=77)
    assert world.boot(5)["action"] == "continue" and "(filling)" in world.describe()
    before = len(world.requests())
    assert world.download(5)["result"] == "ready"
    assert len(world.requests()) == before  # every file was there already
    # the newest journal file cut short (a write the power cut): the one before it is the journal
    journals = sorted((world.update / name for name in ("journal.a", "journal.b")),
                      key=lambda path: int(path.read_text().split("sequence ")[1].split()[0]))
    newest = journals[-1]
    whole = newest.read_bytes()
    newest.write_bytes(whole[:len(whole) // 2])
    assert "(filling)" in world.describe()
    assert world.boot(5)["action"] == "continue"
    assert world.download(5)["result"] == "ready"
    newest.write_bytes(b"")
    journals[0].write_bytes(b"garbage")
    # (both lost: the app is as installed, and the update can be taken again)
    assert world.describe() == "no journal" and world.boot(5)["action"] == "continue"
    assert world.download(5)["result"] == "ready" and world.boot(5)["action"] == "chain"
    assert (world.slots / "a" / "eboot.bin").read_bytes() == files["eboot.bin"]


def test_a_version_that_never_starts_well_goes_back(world):
    world.install(5, 6)
    world.release(7)
    assert world.check(6)["result"] == "newer" and world.download(6)["result"] == "ready"
    # two launches of build 7 that never say they started well
    for starts in (1, 2):
        boot = world.boot(5)
        assert boot["action"] == "chain" and boot["path"].endswith("/b/eboot.bin")
        assert f"trial_starts {starts}" in world.describe()
        assert world.boot(7)["from_slot"] == 1
    back = world.boot(5)
    assert (back["action"], back["rolled_back"], back["rolled_back_build"]) == ("chain", 1, 7)
    assert back["path"].endswith("/a/eboot.bin")
    assert world.boot(6)["from_slot"] == 1
    # build 7 is not offered again by itself; asked for by hand it can be tried again
    quiet = world.check(6)
    assert quiet["result"] == "latest" and "did not start" in quiet["line"]
    assert world.check(6, manual=True)["result"] == "newer"


def test_first_update_never_starts_well(world):
    # with no version before it, the installed program is what goes on
    world.release(8)
    assert world.check(5)["result"] == "newer" and world.download(5)["result"] == "ready"
    assert world.boot(5)["action"] == "chain" and world.boot(5)["action"] == "chain"
    last = world.boot(5)
    assert (last["action"], last["rolled_back"], last["rolled_back_build"]) == ("continue", 1, 8)
    assert world.boot(5)["action"] == "continue"


def test_program_that_cannot_be_started(world):
    world.install(5, 6)
    assert world.boot(5)["action"] == "chain"
    world.run("chainfail")
    assert "active a (trial)" in world.describe()
    assert world.boot(5)["action"] == "chain"
    world.run("chainfail")
    assert world.boot(5) == {"action": "continue", "path": "-", "from_slot": 0, "rolled_back": 1, "rolled_back_build": 6,
                             "first_start": 1}
    # a slot's file gone from the card: the installed program goes on
    world.release(7)
    assert world.check(5, manual=True)["result"] == "newer" and world.download(5)["result"] == "ready"
    assert world.boot(5)["action"] == "chain"
    (world.slots / "a" / "eboot.bin").unlink() if "active a" in world.describe() else (world.slots / "b" / "eboot.bin").unlink()
    assert world.boot(5)["action"] == "continue"


def test_channels(world):
    # newest first: a nightly, a beta, a stable, an older nightly
    world.release(4, channel="nightly")
    world.release(6)
    world.release(7, channel="beta")
    world.release(8, channel="nightly")
    stable = world.check(5)
    assert (stable["result"], stable["build"], stable["requests"]) == ("newer", 6, 3)
    beta = world.check(5, channel="beta")
    assert (beta["result"], beta["build"], beta["requests"]) == ("newer", 7, 3)
    nightly = world.check(5, channel="nightly")
    assert (nightly["result"], nightly["build"], nightly["requests"]) == ("newer", 8, 3)
    assert "releases?per_page=8 -> 200" in world.requests()[-3]
    # the kept list is the nightly's: back on a steadier channel it is not taken
    assert world.feed_run("offer", 5)["result"] == "latest"
    assert world.feed_run("offer", 5, channel="beta")["result"] == "latest"
    assert world.feed_run("download", 5)["result"] == "latest"
    # a stable release newer than the beta: the beta channel takes it, and nightly too
    world.release(9)
    assert world.check(5, channel="beta")["build"] == 9
    assert world.check(8, channel="nightly")["build"] == 9
    # a feed that wrongly answers a prerelease as the latest release: passed over
    world.switch(latest_prerelease=True)
    world.release(10, channel="beta")
    assert world.check(9, manual=True)["result"] == "latest"
    # a list that says a steadier channel than its tag is taken by the tag's channel only; one that says a less
    # steady channel than its tag is not taken on the tag's
    world.switch()
    world.release(11, prerelease=True)
    assert world.check(9, manual=True)["result"] == "latest"
    for tag, expected in (("vita-b13", (0, 13)), ("vita-b14-beta", (1, 14)), ("vita-b15-nightly", (2, 15)), ("v1.0", (0, 0)),
                          ("b7-nightly-beta", (1, 0)), ("x-b12a", (0, 0))):
        (world.feed / "one.json").write_text(json.dumps({"tag_name": tag, "prerelease": expected[0] > 0, "draft": False,
                                                          "assets": [{"name": "warthog-vita-update.json", "id": 5}]}))
        out = world.run("release", world.feed / "one.json", "nightly").split()
        assert (int(out[out.index("channel") + 1]), int(out[out.index("build") + 1])) == expected, tag


def test_prerelease_only(world):
    world.release(7, channel="beta")
    assert world.check(5)["result"] == "latest"
    world.switch(latest_prerelease=True)
    assert world.check(5, manual=True)["result"] == "latest"
    assert not (world.update / "offer.json").exists()
    assert world.check(5, channel="beta")["result"] == "newer"
    # the beta channel's list is not taken once the player is back on stable
    assert world.feed_run("offer", 5)["result"] == "latest"
    assert world.feed_run("download", 5)["result"] == "latest"
    # and a nightly is not a beta's
    world.release(8, channel="nightly")
    assert world.check(5, channel="beta", manual=True)["build"] == 7


def test_rate_limit_backs_off(world):
    world.release(6)
    world.switch(rate_limit=True)
    world.switch(rate_limit=True, now=1000000)
    limited = world.check(5, now=1000000)
    assert limited["result"] == "wait" and limited["requests"] == 1 and "wait_until 1001800" in limited["text"]
    before = len(world.requests())
    assert world.check(5, now=1000600)["result"] == "wait"
    assert world.check(5, now=1000600, manual=True)["result"] == "wait"
    assert len(world.requests()) == before
    world.switch()
    assert world.check(5, now=1001801)["result"] == "newer"
    world.switch(status=429)
    assert "wait_until 1005401" in world.check(5, now=1001801, manual=True)["text"]
    world.switch(rate_limit=True, retry_after=120)
    assert "wait_until 1010120" in world.check(5, now=1010000)["text"]
    world.switch(status=500)
    assert world.check(5, now=1020000)["result"] == "unreachable"


def test_offline_is_quiet(world):
    world.release(6)
    world.switch(down=True)
    assert world.check(5)["result"] == "unreachable"
    world.server.kill()
    world.server.wait()
    off = world.check(5)
    assert off["result"] == "unreachable" and off["requests"] == 1
    assert world.boot(5)["action"] == "continue"
    assert not world.update.exists() or not any(world.update.iterdir())


def test_lists_that_are_refused(world):
    good = {"format": "warthog-vita-update 1", "app": APP, "channel": "stable", "version": "0.9.3 (build 9)", "build": 9,
            "tag": "vita-b9", "minimum_updater": 1,
            "files": [{"name": "eboot.bin", "asset": "warthog-vita-b9-eboot.bin", "size": 300000, "sha256": "0" * 64}]}

    def with_list(number, **changes):
        text = dict(good, **changes)
        world.release(number, text=json.dumps(text).encode())
        return world.check(5, manual=True)

    bad_names = ["../maps/bloodgulch.map", "maps/ui.map", "/eboot.bin", "ux0:data/x", ".hidden", "a\\b", ""]
    for index, name in enumerate(bad_names):
        files = good["files"] + [{"name": name, "asset": "x", "size": 5, "sha256": "0" * 64}]
        assert with_list(10 + index, files=files)["result"] == "refused", name
    assert with_list(30, app="WRTV00001")["result"] == "refused"
    assert with_list(31, format="warthog-vita-update 2")["result"] == "refused"
    assert with_list(32, files=good["files"][:0] + [dict(good["files"][0], name="other.bin")])["result"] == "refused"
    assert with_list(33, tag="../x")["result"] == "refused"
    assert with_list(37, channel="release")["result"] == "refused"
    assert with_list(34, files=[dict(good["files"][0], asset="../../x")])["result"] == "refused"
    needs = with_list(35, minimum_updater=2)
    assert needs["result"] == "needs-install" and "VPK" in needs["line"]
    assert world.download(5)["result"] == "needs-install"
    assert with_list(36, extra={"nested": [1, {"a": None}]}, build=36)["result"] == "newer"
    for name in ["eboot.bin", "shaders.pak", "a-b_c.1"]:
        assert world.run("name", name) == "valid"
    for name in bad_names + ["x" * 60, "a b", "a/b"]:
        assert world.run("name", name) == "refused"


def test_card_space_and_a_newer_install(world):
    world.release(6)
    assert world.check(5)["result"] == "newer"
    full = world.download(5, free=1 << 20)
    assert full["result"] == "no-space" and "needs 5 MB free" in full["line"]
    assert not (world.slots / "a" / "eboot.bin.part").exists()
    assert world.download(5)["result"] == "ready"
    # a VPK of a build as new as the slot's is installed over the app: the slot is left alone
    assert world.boot(6)["action"] == "continue" and world.boot(9)["action"] == "continue"
    assert "active -" in world.describe()


def folder_files(folder: Path) -> dict:
    return {str(path.relative_to(folder)): path.read_bytes() for path in sorted(folder.rglob("*")) if path.is_file()}


def test_saves_copied_before_a_new_save_format(world):
    data = world.card / "data"
    (data / "saves" / "z" / "halo2").mkdir(parents=True)
    (data / "saves" / "z" / "halo2" / "progress.bin").write_bytes(payload(77, 200000))
    world.before = tree_hash(data) + tree_hash(world.card / "app")
    saves = folder_files(data / "saves")
    # an update that says nothing of the saves, and one of the same format: no copy
    world.install(5, 6)
    world.install(5, 7, save_format=1)
    assert not list(data.glob("saves-backup-*"))
    # a higher format: the saves copied before the version starts, named by the day and the build that wrote them
    world.release(8, save_format=2)
    assert world.check(7)["result"] == "newer" and world.download(7)["result"] == "ready"
    assert not list(data.glob("saves-backup-*"))
    boot = world.boot(5, full=True, now=1798416000)
    assert (boot["action"], boot["backup_made"], boot["backup"]) == ("chain", 1, "saves-backup-20261228-b7")
    assert folder_files(data / "saves-backup-20261228-b7") == saves and folder_files(data / "saves") == saves
    assert world.boot(8)["from_slot"] == 1 and world.ok(8) == 1
    assert world.boot(5, full=True, now=1798416000)["backup_made"] == 0
    assert len(list(data.glob("saves-backup-*"))) == 1
    # the next change of format on the same day from the same build number: a folder of its own, the first as it was
    world.release(9, save_format=3)
    assert world.check(8)["result"] == "newer" and world.download(8)["result"] == "ready"
    (data / "saves-backup-20261228-b8").mkdir()
    (data / "saves-backup-20261228-b8" / "mine.txt").write_bytes(b"the player's own")
    boot = world.boot(5, full=True, now=1798416000)
    assert (boot["backup_made"], boot["backup"]) == (1, "saves-backup-20261228-b8-2")
    assert folder_files(data / "saves-backup-20261228-b8") == {"mine.txt": b"the player's own"}
    assert folder_files(data / "saves-backup-20261228-b8-2") == saves
    # that version never starts well: it is put back, nothing is restored, and the copy's folder is said
    assert world.boot(9)["from_slot"] == 1 and world.boot(5)["action"] == "chain"
    back = world.boot(5, full=True)
    assert (back["rolled_back"], back["rolled_back_build"], back["backup"]) == (1, 9, "saves-backup-20261228-b8-2")
    assert folder_files(data / "saves") == saves


def test_no_room_for_the_saves_copy_refuses_the_update(world):
    data = world.card / "data"
    saves = folder_files(data / "saves")
    world.release(6, save_format=2)
    assert world.check(5)["result"] == "newer" and world.download(5)["result"] == "ready"
    boot = world.boot(5, full=True, free=1 << 20)
    assert (boot["action"], boot["backup_made"], boot["backup_failed"]) == ("continue", 0, 1)
    assert "memory card is full" in boot["why"] and "5 MB free" in boot["why"]
    assert not list(data.glob("saves-backup-*")) and folder_files(data / "saves") == saves
    assert "active -" in world.describe() and "staged -" in world.describe()
    assert world.boot(5)["action"] == "continue"
    # with room it can be taken again, and is
    assert world.check(5, manual=True)["result"] == "newer" and world.download(5)["result"] == "ready"
    assert world.boot(5, full=True)["backup_made"] == 1
    # the installed program already writes that format: no copy
    for folder in data.glob("saves-backup-*"):
        for path in sorted(folder.rglob("*"), reverse=True):
            path.unlink() if path.is_file() else path.rmdir()
        folder.rmdir()
    world.release(7, save_format=2)
    assert world.check(6)["result"] == "newer" and world.download(6)["result"] == "ready"
    assert world.boot(5, save_format=2, full=True)["backup_made"] == 0 and not list(data.glob("saves-backup-*"))


# ---------- an app of three programs (eboot.bin, halo2.bin, halo3.bin: port/vita/build.py --vita-all-games)

PROGRAMS = ("eboot.bin", "halo2.bin", "halo3.bin")


def three(build, **same):
    """an update's files: the three programs and the shaders, each this build's own; same: a name's bytes given"""
    files = {"eboot.bin": payload(build, 300000), "halo2.bin": payload(build + 2000, 260000),
             "halo3.bin": payload(build + 3000, 280000), "shaders.pak": payload(build + 1000, 40000)}
    files.update({name.replace("_", "."): data for name, data in same.items()})
    return files


def downloads(world, since=0):
    """the update's files asked of the server since a count of requests, by the app's name for each"""
    return [line.split(" -> ")[0].rsplit("-", 1)[-1] for line in world.requests()[since:] if "/releases/download/" in line
            and ".json" not in line]


def test_three_programs_taken_and_each_started_from_the_slot(world):
    files = world.release(6, files=three(6))
    assert world.check(5)["result"] == "newer"
    got = world.download(5)
    assert (got["result"], got["requests"], got["reused"]) == ("ready", 4, 0)
    assert sorted(downloads(world)) == sorted(files)
    for name, data in files.items():
        assert (world.slots / "a" / name).read_bytes() == data
    assert "a=build 6 (4 files)" in world.describe()
    boot = world.boot(5)
    assert boot["action"] == "chain" and boot["path"] == str(world.slots / "a" / "eboot.bin")
    # each of the slot's programs is this build: started, it finds itself in the slot (its files' folder) and goes on
    for _ in PROGRAMS:
        assert world.boot(6)["from_slot"] == 1
    assert world.ok(6) == 1
    assert world.boot(5)["action"] == "chain" and "(trial)" not in world.describe()


def test_a_program_that_did_not_change_is_copied_not_downloaded(world):
    # the installed app has the two other programs; build 6 changes eboot.bin and halo3.bin alone
    installed = three(5)
    for name in ("halo2.bin", "halo3.bin"):
        (world.card / "app" / name).write_bytes(installed[name])
    world.before = tree_hash(world.card / "data") + tree_hash(world.card / "app")
    files = world.release(6, files=three(6, halo2_bin=installed["halo2.bin"]))
    assert world.check(5)["result"] == "newer"
    since = len(world.requests())
    got = world.download(5)
    assert (got["result"], got["requests"], got["reused"]) == ("ready", 3, 1)
    assert sorted(downloads(world, since)) == ["eboot.bin", "halo3.bin", "shaders.pak"]
    assert "halo2.bin is the same as in the installed app" in world.log
    for name, data in files.items():
        assert (world.slots / "a" / name).read_bytes() == data
    assert world.boot(5)["action"] == "chain" and world.boot(6)["from_slot"] == 1 and world.ok(6) == 1
    # build 7 changes eboot.bin alone: the rest comes from the slot that runs, and nothing but eboot.bin is asked for
    files = world.release(7, files=three(7, halo2_bin=files["halo2.bin"], halo3_bin=files["halo3.bin"],
                                         shaders_pak=files["shaders.pak"]))
    assert world.check(6)["result"] == "newer"
    since = len(world.requests())
    got = world.download(6)
    assert (got["result"], got["requests"], got["reused"]) == ("ready", 1, 3)
    assert downloads(world, since) == ["eboot.bin"]
    assert world.log.count("is the same as in the other slot") == 3
    for name, data in files.items():
        assert (world.slots / "b" / name).read_bytes() == data
    assert world.boot(5)["path"].endswith("/b/eboot.bin")


def test_an_installed_file_of_the_same_size_but_other_bytes_is_downloaded(world):
    files = three(6)
    (world.card / "app" / "halo2.bin").write_bytes(payload(77, len(files["halo2.bin"])))
    world.before = tree_hash(world.card / "data") + tree_hash(world.card / "app")
    world.release(6, files=files)
    assert world.check(5)["result"] == "newer"
    # (the next build's program is often the size of the installed one: its download, cut off, still goes on from
    # where it stopped - the installed file is read and found another, and the part file is not touched)
    world.switch(cut_after=100000, only="halo2.bin")
    assert world.download(5)["result"] == "interrupted"
    assert (world.slots / "a" / "halo2.bin.part").stat().st_size == 100000
    world.switch()
    since = len(world.requests())
    got = world.download(5)
    assert (got["result"], got["reused"]) == ("ready", 0)
    assert "halo2.bin -> 206 range=bytes=100000-" in world.requests()[since]
    assert (world.slots / "a" / "halo2.bin").read_bytes() == files["halo2.bin"]
    # a copy cut off (the power) leaves a part file the next try writes over
    world.release(7, files=three(7, halo2_bin=files["halo2.bin"]))
    assert world.check(5, manual=True)["result"] == "newer"
    (world.card / "app" / "halo2.bin").unlink()
    (world.card / "app" / "halo3.bin").write_bytes(three(7)["halo3.bin"])
    world.before = tree_hash(world.card / "data") + tree_hash(world.card / "app")
    world.download(5, die="download-after-copy", code=77)
    assert "(filling)" in world.describe() and world.boot(5)["action"] == "continue"
    again = world.download(5)
    assert again["result"] == "ready"
    assert (world.slots / "a" / "halo3.bin").read_bytes() == three(7)["halo3.bin"]


def test_three_programs_cut_in_the_middle_goes_on(world):
    files = world.release(6, files=three(6))
    assert world.check(5)["result"] == "newer"
    # the second program's download is cut: the first is whole in the slot, the second a part
    world.switch(cut_after=100000, only="halo2.bin")
    assert world.download(5)["result"] == "interrupted"
    assert (world.slots / "a" / "eboot.bin").read_bytes() == files["eboot.bin"]
    assert (world.slots / "a" / "halo2.bin.part").stat().st_size == 100000
    assert not (world.slots / "a" / "halo3.bin").exists()
    assert world.boot(5)["action"] == "continue" and "(filling)" in world.describe()
    world.switch()
    since = len(world.requests())
    assert world.download(5)["result"] == "ready"
    asked = [line for line in world.requests()[since:] if "/releases/download/" in line]
    # the first program is not asked for again; the second from where it stopped
    assert not any("eboot.bin" in line for line in asked)
    assert "halo2.bin -> 206 range=bytes=100000-" in asked[0]
    for name, data in files.items():
        assert (world.slots / "a" / name).read_bytes() == data
    assert world.boot(5)["action"] == "chain"


def test_a_bad_hash_on_one_program_refuses_the_whole_update(world):
    world.release(6, files=three(6))
    assert world.check(5)["result"] == "newer"
    world.switch(bad_hash=True, only="halo3.bin")
    bad = world.download(5)
    assert bad["result"] == "refused" and "does not match" in bad["line"]
    assert "halo3.bin does not match its list's SHA-256" in world.log
    assert not (world.slots / "a" / "halo3.bin").exists() and not (world.slots / "a" / "halo3.bin.part").exists()
    # the slot is not whole: never the one that starts, however often the app is started
    for _ in range(3):
        assert world.boot(5) == {"action": "continue", "path": "-", "from_slot": 0, "rolled_back": 0,
                                 "rolled_back_build": 0, "first_start": 1}
    assert "(filling)" in world.describe() and "active -" in world.describe()
    assert world.download(5)["result"] == "refused"
    world.switch()
    assert world.download(5)["result"] == "ready" and world.boot(5)["action"] == "chain"


@pytest.mark.parametrize("name", ["halo2.bin", "halo3.bin"])
def test_a_slot_without_one_of_its_programs_never_starts(world, name):
    world.release(6, files=three(6))
    assert world.check(5)["result"] == "newer" and world.download(5)["result"] == "ready"
    # downloaded and checked, then one program lost (or changed) before the swap: the swap's own check refuses the slot
    data = bytearray((world.slots / "a" / name).read_bytes())
    data[-1] ^= 1
    (world.slots / "a" / name).write_bytes(data)
    assert world.boot(5)["action"] == "continue"
    assert f"slot file {name} does not match its SHA-256" in world.log
    assert "active -" in world.describe() and "staged -" in world.describe()
    # taken again and kept; then the program lost from the slot that runs: the installed app goes on, and says so
    assert world.check(5, manual=True)["result"] == "newer" and world.download(5)["result"] == "ready"
    assert world.boot(5)["action"] == "chain" and world.boot(6)["from_slot"] == 1 and world.ok(6) == 1
    (world.slots / "a" / name).unlink()
    back = world.boot(5)
    assert (back["action"], back["path"], back["rolled_back"], back["rolled_back_build"]) == ("continue", "-", 1, 6)


def test_three_programs_go_back_together(world):
    first = world.install(5, 6, files=three(6))
    second = world.release(7, files=three(7))
    assert world.check(6)["result"] == "newer" and world.download(6)["result"] == "ready"
    # two starts of build 7 that never say they started well (whichever of its programs was started)
    for _ in range(2):
        assert world.boot(5)["path"].endswith("/b/eboot.bin")
        assert world.boot(7)["from_slot"] == 1
    back = world.boot(5)
    assert (back["action"], back["rolled_back"], back["rolled_back_build"]) == ("chain", 1, 7)
    assert back["path"].endswith("/a/eboot.bin")
    # the slot gone back to holds build 6's three programs, whole, and build 7's are not the ones started
    for name in PROGRAMS:
        assert (world.slots / "a" / name).read_bytes() == first[name] != second[name]
    assert world.boot(6)["from_slot"] == 1 and "active a" in world.describe() and "bad 7" in world.describe()


def test_card_space_for_three_programs(world):
    files = three(6)
    world.release(6, files=files)
    assert world.check(5)["result"] == "newer"
    total = sum(len(data) for data in files.values())
    full = world.download(5, free=total + (4 << 20) - 1)
    assert full["result"] == "no-space" and not (world.slots / "a" / "eboot.bin.part").exists()
    assert world.download(5, free=total + (4 << 20))["result"] == "ready"
