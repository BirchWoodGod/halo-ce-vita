"""The Vita app's self-updater (port/vita/update/vita_update_core.c) on a PC.

The core and its plain HTTP are compiled into a small program (port/vita/tests/update_test.c) as a 64-bit and a 32-bit
build - the Vita is 32-bit -, with a key made for the test run in place of the app's. A folder stands in for the memory
card and tools/vita_update_feed.py for the GitHub Releases API, on 127.0.0.1 only: nothing here asks the internet.

    python3 -m pytest tools/test_vita_update.py

Each test hashes the card's map, made-level and save folders before and after, and reads the list of every path the
core handed its port: none may lie outside the update folder."""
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
           GAME / "port/linux/src/update_signature.c", GAME / "port/linux/game/content_sha256.c",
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
        if relative.parts[0] == "update":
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
        self.feed = tmp_path / "feed"
        self.audit = tmp_path / "audit.txt"
        self.feed.mkdir(parents=True)
        for name, size in (("maps/bloodgulch.map", 70000), ("maps/ui.map", 9000), ("maps_halo2_xbox/lockout.map", 30000),
                           ("vitamaps/halo3/guardian/guardian.h3level", 50000), ("vitamaps/halo3/guardian/delta.idx", 700),
                           ("saves/z/profile.sav", 4000), ("config.toml", 300)):
            path = self.card / "data" / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(hashlib.sha256(name.encode()).digest() * (size // 32))
        self.before = tree_hash(self.card / "data")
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
        assert tree_hash(self.card / "data") == self.before
        if self.audit.exists():
            for line in self.audit.read_text().splitlines():
                path = line.split(" ", 1)[1]
                assert path == str(self.update) or path.startswith(str(self.update) + "/"), line
                assert ".." not in path

    def write(self):
        (self.feed / "releases.json").write_text(json.dumps(self.releases))
        (self.feed / "state.json").write_text(json.dumps(self.state))

    def switch(self, **state):
        self.state = state
        self.write()

    def release(self, build, files=None, prerelease=False, app=APP, minimum_updater=1, key=None, text=None, draft=False):
        """a release made as the maintainer makes one (tools/vita_update_sign.py make), newest first in the feed"""
        files = files or {"eboot.bin": payload(build, 300000), "shaders.pak": payload(build + 1000, 40000)}
        source = self.feed / f"src{build}"
        source.mkdir(exist_ok=True)
        for name, data in files.items():
            (source / name).write_bytes(data)
        folder = self.feed / f"b{build}"
        arguments = ["make", "--key", str(key or self.key), "--out", str(folder), "--app", app, "--build", str(build),
                     "--version", f"0.9.3 (build {build})", "--tag", f"vita-b{build}", "--channel",
                     "testing" if prerelease else "release", "--minimum-updater", str(minimum_updater),
                     *[f"{name}={source / name}" for name in files]]
        sys.argv = ["vita_update_sign.py", *arguments]
        assert vita_update_sign.main() == 0
        if text is not None:
            # (a list written by hand, signed with the same key)
            (folder / vita_update_sign.LIST_NAME).write_bytes(text)
            signature = vita_update_sign.sign_bytes(key or self.key, text, folder)
            (folder / (vita_update_sign.LIST_NAME + ".sig")).write_text(signature.hex() + "\n")
        self.releases.insert(0, {"tag": f"vita-b{build}", "prerelease": prerelease, "draft": draft, "dir": f"b{build}"})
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

    def feed_run(self, command, build, channel="release", manual=False, **more):
        out = self.run(command, build, channel, self.api, REPOSITORY, *(["manual"] if manual else []), **more)
        words = out.split()
        return {"result": words[0], "build": int(words[2]), "requests": int(words[words.index("requests") + 1]),
                "line": out.split(" line ", 1)[1] if " line " in out else "", "text": out} if words else {}

    def check(self, build, **more):
        return self.feed_run("check", build, **more)

    def download(self, build, **more):
        return self.feed_run("download", build, **more)

    def boot(self, build, **more):
        words = self.run("boot", build, **more).split()
        if not words:
            return {}
        return {"action": words[0], "path": words[2], "from_slot": int(words[4]), "rolled_back": int(words[6]),
                "rolled_back_build": int(words[8]), "first_start": int(words[10])}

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
    assert not (world.update / "a").exists() and not (world.update / "b").exists()


def test_update_taken_started_and_kept(world):
    files = world.release(6)
    found = world.check(5)
    assert (found["result"], found["build"]) == ("newer", 6) and "0.9.3 (build 6) is out" in found["line"]
    assert world.boot(5)["action"] == "continue"
    got = world.download(5)
    assert got["result"] == "ready" and got["requests"] == 2
    assert world.check(5)["result"] == "ready"
    for name, data in files.items():
        assert (world.update / "a" / name).read_bytes() == data
    # the next launch: the installed program checks the slot and starts its program; that one is on trial
    boot = world.boot(5)
    assert boot["action"] == "chain" and boot["path"] == str(world.update / "a" / "eboot.bin")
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
    assert (world.update / "a" / "eboot.bin").exists() and (world.update / "b" / "eboot.bin").exists()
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
    assert world.boot(5)["action"] == "continue" and not (world.update / "a").exists()
    world.release(7)
    assert world.check(5)["result"] == "newer"


def test_cut_download_goes_on(world):
    files = world.release(6)
    assert world.check(5)["result"] == "newer"
    world.switch(cut_after=100000)
    cut = world.download(5)
    assert cut["result"] == "interrupted"
    assert (world.update / "a" / "eboot.bin.part").stat().st_size == 100000
    assert world.boot(5)["action"] == "continue"
    # cut again, further on; then the rest
    world.switch(cut_after=50000)
    assert world.download(5)["result"] == "interrupted"
    assert (world.update / "a" / "eboot.bin.part").stat().st_size == 150000
    world.switch()
    before = len(world.requests())
    assert world.download(5)["result"] == "ready"
    asked = world.requests()[before:]
    assert "eboot.bin -> 206 range=bytes=150000-" in asked[0]
    assert (world.update / "a" / "eboot.bin").read_bytes() == files["eboot.bin"]
    assert not (world.update / "a" / "eboot.bin.part").exists()
    assert world.boot(5)["action"] == "chain"


def test_cut_download_server_without_ranges(world):
    files = world.release(6)
    assert world.check(5)["result"] == "newer"
    world.switch(cut_after=100000)
    assert world.download(5)["result"] == "interrupted"
    world.switch(no_range=True, redirect=True, chunked=True)
    assert world.check(5, manual=True)["result"] == "newer"
    assert world.download(5)["result"] == "ready"
    assert (world.update / "a" / "eboot.bin").read_bytes() == files["eboot.bin"]


def test_bad_hash_refused(world):
    world.release(6)
    assert world.check(5)["result"] == "newer"
    world.switch(bad_hash=True)
    bad = world.download(5)
    assert bad["result"] == "refused" and "does not match" in bad["line"]
    assert not (world.update / "a" / "eboot.bin").exists() and not (world.update / "a" / "eboot.bin.part").exists()
    assert world.boot(5)["action"] == "continue"
    assert "(filling)" in world.describe()
    # a file changed on the card after its download is caught when the slot is to start
    world.switch()
    assert world.download(5)["result"] == "ready"
    data = bytearray((world.update / "a" / "shaders.pak").read_bytes())
    data[100] ^= 1
    (world.update / "a" / "shaders.pak").write_bytes(data)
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
    world.run("download", 5, "release", world.api, REPOSITORY, die="download-after-file:1", code=77)
    assert world.boot(5)["action"] == "continue"
    world.run("download", 5, "release", world.api, REPOSITORY, die="download-before-ready", code=77)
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
    assert (world.update / "a" / "eboot.bin").read_bytes() == files["eboot.bin"]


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
    (world.update / "a" / "eboot.bin").unlink() if "active a" in world.describe() else (world.update / "b" / "eboot.bin").unlink()
    assert world.boot(5)["action"] == "continue"


def test_channels(world):
    world.release(6)
    world.release(7, prerelease=True)
    stable = world.check(5)
    assert (stable["result"], stable["build"]) == ("newer", 6)
    testing = world.check(5, channel="testing")
    assert (testing["result"], testing["build"]) == ("newer", 7)
    # a feed that wrongly answers a prerelease as the latest release: passed over
    world.switch(latest_prerelease=True)
    assert world.check(6, manual=True)["result"] == "latest"


def test_prerelease_only(world):
    world.release(7, prerelease=True)
    assert world.check(5)["result"] == "latest"
    world.switch(latest_prerelease=True)
    assert world.check(5, manual=True)["result"] == "latest"
    assert not (world.update / "offer.json").exists()
    assert world.check(5, channel="testing")["result"] == "newer"
    # the testing channel's list is not taken once the player is back on releases
    assert world.feed_run("offer", 5)["result"] == "latest"
    assert world.feed_run("download", 5)["result"] == "latest"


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
    good = {"format": "warthog-vita-update 1", "app": APP, "channel": "release", "version": "0.9.3 (build 9)", "build": 9,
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
    assert not (world.update / "a" / "eboot.bin.part").exists()
    assert world.download(5)["result"] == "ready"
    # a VPK of a build as new as the slot's is installed over the app: the slot is left alone
    assert world.boot(6)["action"] == "continue" and world.boot(9)["action"] == "continue"
    assert "active -" in world.describe()
