"""Runs downloads of the Steam content client (port/linux/src/steam_content)
against content servers on this computer: an item's chunks made by
port/linux/tests/steam_content_download_test.c, served over plain HTTP on
127.0.0.1 by small servers here, and fetched back into a library folder.

- a download killed halfway and started again keeps the chunks it had (each
  checked in place by its SHA-1), fetches only the rest, and ends with every
  file whole; a chunk spoiled on the disk meanwhile is fetched again
- server errors (HTTP 502, refused connections) are retried with a growing
  wait on servers that aren't resting, a burst of them is ridden out, and
  only a chunk failing for good stops the download: "Steam busy" when the
  servers had answered, "Offline" when none ever did

No network beyond 127.0.0.1.

SPDX-FileCopyrightText: Milenko x Horrible Dev
SPDX-License-Identifier: MIT
"""
import os
import re
import signal
import socket
import subprocess
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))

from tools.test_steam_content import TESTS, build, compiler  # noqa: E402

CONTENT = "steamapps/workshop/content/976730/777"
DOWNLOADS = "steamapps/workshop/downloads/976730/777"


class ContentServer:
    """a content server on 127.0.0.1: the chunks in folder, each request
    counted by its chunk; delay seconds before each answer; the first
    failures requests (all of them when None) answered with status instead"""

    def __init__(self, folder, delay=0.0, failures=0, status=502):
        self.folder = Path(folder)
        self.delay = delay
        self.failures = failures
        self.status = status
        self.failed = 0
        self.requests = {}
        self.lock = threading.Lock()
        server = self

        class Handler(BaseHTTPRequestHandler):
            protocol_version = "HTTP/1.1"

            def log_message(self, *args):
                pass

            def do_GET(self):
                name = self.path.rsplit("/", 1)[-1]
                with server.lock:
                    server.requests[name] = server.requests.get(name, 0) + 1
                    fail = server.failures is None or server.failed < server.failures
                    if fail:
                        server.failed += 1
                if fail:
                    self.send_response(server.status)
                    self.send_header("Content-Length", "0")
                    self.end_headers()
                    return
                if server.delay:
                    time.sleep(server.delay)
                path = server.folder / name
                if "/chunk/" not in self.path or not path.is_file():
                    self.send_response(404)
                    self.send_header("Content-Length", "0")
                    self.end_headers()
                    return
                body = path.read_bytes()
                self.send_response(200)
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

        self.http = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        self.http.daemon_threads = True
        self.address = f"127.0.0.1:{self.http.server_address[1]}"
        self.thread = threading.Thread(target=self.http.serve_forever, daemon=True)
        self.thread.start()

    def served(self):
        with self.lock:
            return sum(self.requests.values())

    def close(self):
        self.http.shutdown()
        self.http.server_close()


class RefusedServer:
    """an address on 127.0.0.1 where nothing listens: connections refused"""

    def __init__(self):
        probe = socket.socket()
        probe.bind(("127.0.0.1", 0))
        self.address = f"127.0.0.1:{probe.getsockname()[1]}"
        probe.close()

    def served(self):
        return 0

    def close(self):
        pass


@pytest.fixture(scope="module")
def driver(tmp_path_factory):
    cc = compiler()
    if not cc or os.name == "nt":
        pytest.skip("no POSIX C compiler")
    directory = tmp_path_factory.mktemp("download")
    binary = directory / "steam_content_download_test"
    build(cc, [TESTS / "steam_content_download_test.c"], binary, directory / "objects", [])
    chunks = directory / "chunks"
    chunks.mkdir()
    made = subprocess.run([str(binary), "make", str(chunks)], capture_output=True, text=True, timeout=60)
    assert made.returncode == 0, made.stdout + made.stderr
    count = int(made.stdout.split()[1])
    return binary, chunks, count


def get(binary, library, servers, timeout=120, fast=False):
    return subprocess.run([str(binary), "get", *(["--fast"] if fast else []), str(library),
                           *(server.address for server in servers)], capture_output=True, text=True, timeout=timeout)


def run_with(binary, library, servers, **options):
    try:
        return get(binary, library, servers, **options)
    finally:
        for server in servers:
            server.close()


def test_download_whole(driver, tmp_path):
    """a download from nothing: every chunk once, every file whole"""
    binary, chunks, count = driver
    server = ContentServer(chunks)
    try:
        result = get(binary, tmp_path, [server])
    finally:
        server.close()
    assert "result 0" in result.stdout and "files ok" in result.stdout, result.stdout + result.stderr
    assert server.served() == count
    assert not (tmp_path / DOWNLOADS).exists()


def test_download_resumes(driver, tmp_path):
    """killed halfway, started again: what it had is kept, the rest fetched"""
    binary, chunks, count = driver
    slow = ContentServer(chunks, delay=0.05)
    process = subprocess.Popen([str(binary), "get", str(tmp_path), slow.address], stdout=subprocess.PIPE,
                               stderr=subprocess.PIPE)
    try:
        deadline = time.monotonic() + 60
        while slow.served() < count // 2 and time.monotonic() < deadline and process.poll() is None:
            time.sleep(0.01)
        # (killed the hard way, as a crash or a force quit)
        process.send_signal(signal.SIGKILL)
        process.wait(timeout=30)
    finally:
        slow.close()
    first = slow.served()
    assert count // 2 <= first < count
    part = tmp_path / DOWNLOADS
    assert (part / "maps" / "one.map").is_file()
    assert not (tmp_path / CONTENT).exists()
    # (a chunk already there spoiled on the disk: fetched again, not kept)
    with open(part / "maps" / "one.map", "r+b") as spoiled:
        spoiled.seek(10)
        byte = spoiled.read(1)
        spoiled.seek(10)
        spoiled.write(bytes([byte[0] ^ 0xFF]))
    server = ContentServer(chunks)
    try:
        result = get(binary, tmp_path, [server])
    finally:
        server.close()
    assert "result 0" in result.stdout and "files ok" in result.stdout, result.stdout + result.stderr
    kept = [line for line in result.stderr.splitlines() if "chunks (" in line and "kept" in line]
    assert kept, result.stderr
    kept_chunks = int(kept[0].split(" chunks (")[0].rsplit(" ", 1)[-1])
    # (the chunks written before the kill were kept: only the rest fetched,
    # the spoiled one among them)
    assert kept_chunks >= first - 4 * 2 - 1, (kept_chunks, first)
    assert server.served() == count - kept_chunks
    assert server.served() < count
    assert not part.exists()


def test_download_installed_again(driver, tmp_path):
    """an item already whole fetched again (an update with nothing new): nothing asked of the servers"""
    binary, chunks, count = driver
    server = ContentServer(chunks)
    try:
        assert "files ok" in get(binary, tmp_path, [server]).stdout
        first = server.served()
        again = get(binary, tmp_path, [server])
    finally:
        server.close()
    assert "result 0" in again.stdout and "files ok" in again.stdout, again.stdout + again.stderr
    assert first == count and server.served() == count


def test_download_rides_out_server_errors(driver, tmp_path):
    """one server always 502, one refusing, one 502 for its first 40: the
    download ends whole, the failing ones resting instead of asked again and
    again, and the log's lines whole"""
    binary, chunks, count = driver
    bad, refused, flaky, good = (ContentServer(chunks, failures=None), RefusedServer(),
                                 ContentServer(chunks, failures=40), ContentServer(chunks, delay=0.01))
    result = run_with(binary, tmp_path, [bad, refused, flaky, good], fast=True)
    assert "result 0" in result.stdout and "files ok" in result.stdout, result.stdout + result.stderr
    # (each chunk fetched once whole)
    assert good.served() + flaky.served() - flaky.failed == count
    # (a server that keeps failing rests: far fewer asks than chunks)
    assert bad.served() < count // 2, bad.served()
    assert not re.search(r"could not connect to 127\.0\.0\.1\d", result.stderr), result.stderr
    assert "HTTP 502" in result.stderr


def test_download_outlasts_an_outage(driver, tmp_path):
    """the only server failing its first 40 requests (ten for each of the four
    chunks being fetched, past the six tries a chunk once had): retried with
    a growing wait, "Retrying" on the way, then whole"""
    binary, chunks, count = driver
    server = ContentServer(chunks, failures=40)
    result = run_with(binary, tmp_path, [server], fast=True)
    assert "result 0" in result.stdout and "files ok" in result.stdout, result.stdout + result.stderr
    assert "retrying seen" in result.stdout


def test_download_gives_up_on_servers(driver, tmp_path):
    """servers that answer but always fail: given up after a chunk's tries,
    as Steam busy (8), not Offline"""
    binary, chunks, count = driver
    result = run_with(binary, tmp_path, [ContentServer(chunks, failures=None), RefusedServer()], fast=True)
    assert "result 8 " in result.stdout, result.stdout + result.stderr
    assert (tmp_path / DOWNLOADS).is_dir()


def test_download_offline(driver, tmp_path):
    """no server ever answers: Offline (3)"""
    binary, chunks, count = driver
    result = run_with(binary, tmp_path, [RefusedServer(), RefusedServer()], fast=True)
    assert "result 3 " in result.stdout, result.stdout + result.stderr


if __name__ == "__main__":
    sys.exit(pytest.main([__file__, "-v"]))


INSTALL = "steamapps/common/Halo The Master Chief Collection"


@pytest.fixture(scope="module")
def depot_driver(driver, tmp_path_factory):
    binary = driver[0]
    chunks = tmp_path_factory.mktemp("depot") / "chunks"
    chunks.mkdir()
    made = subprocess.run([str(binary), "make-depot", str(chunks)], capture_output=True, text=True, timeout=60)
    assert made.returncode == 0, made.stdout + made.stderr
    words = made.stdout.split()
    return binary, chunks, int(words[words.index("chunks") + 1]), int(words[words.index("wanted") + 1])


def get_depot(binary, library, servers, timeout=120):
    return subprocess.run([str(binary), "get-depot", str(library), *(server.address for server in servers)],
                          capture_output=True, text=True, timeout=timeout)


def test_depot_wanted_folders_only(depot_driver, tmp_path):
    """a title's depot of MCC: only the folders its mode reads fetched, put
    in MCC's install where the mode's finder looks; what the player already
    has there left alone; a second GET fetches nothing"""
    binary, chunks, count, wanted = depot_driver
    other = tmp_path / INSTALL / "halo1" / "maps" / "bloodgulch.map"
    other.parent.mkdir(parents=True)
    other.write_bytes(b"the player's own")
    server = ContentServer(chunks)
    try:
        result = get_depot(binary, tmp_path, [server])
    finally:
        server.close()
    assert "result 0" in result.stdout and "depot files ok" in result.stdout, result.stdout + result.stderr
    assert server.served() == wanted < count
    assert (tmp_path / INSTALL / "halo2" / "h2_maps_win64_dx11" / "shared.map").is_file()
    assert not (tmp_path / INSTALL / "halo2" / "preload").exists()
    assert other.read_bytes() == b"the player's own"
    # (nothing left where it was put together)
    assert not (tmp_path / "steamapps" / "downloading").exists()
    again = ContentServer(chunks)
    try:
        result = get_depot(binary, tmp_path, [again])
    finally:
        again.close()
    assert "result 0" in result.stdout and "depot files ok" in result.stdout, result.stdout + result.stderr
    assert again.served() == 0


def test_depot_placed(depot_driver, tmp_path):
    """a title's depot placed as the Android app has it: each part's files in
    a folder of its own, the part's path left off, the files keep refuses
    never fetched, nothing in MCC's install; a second GET fetches nothing"""
    binary, chunks, count, wanted = depot_driver
    server = ContentServer(chunks)
    try:
        result = subprocess.run([str(binary), "get-depot-placed", str(tmp_path), server.address],
                                capture_output=True, text=True, timeout=120)
    finally:
        server.close()
    assert "result 0" in result.stdout, result.stdout + result.stderr
    assert f"shared {10 * 65536 + 77}" in result.stdout, result.stdout
    assert (tmp_path / "maps_halo2_mcc" / "shared.map").is_file()
    assert (tmp_path / "h2_fonts" / "conduit-13").stat().st_size == 900
    assert not (tmp_path / "maps_halo2_mcc" / "lockout.map").exists()
    assert not (tmp_path / INSTALL).exists()
    assert not (tmp_path / "steamapps" / "downloading").exists()
    # (lockout.map's six chunks never asked for)
    assert server.served() == wanted - 6
    again = ContentServer(chunks)
    try:
        result = subprocess.run([str(binary), "get-depot-placed", str(tmp_path), again.address],
                                capture_output=True, text=True, timeout=120)
    finally:
        again.close()
    assert "result 0" in result.stdout, result.stdout + result.stderr
    assert again.served() == 0


def test_depot_install_link_refused(depot_driver, tmp_path):
    """a title's depot: an install folder that is a link refused before
    anything is fetched or made"""
    binary, chunks, count, wanted = depot_driver
    elsewhere = tmp_path / "elsewhere"
    elsewhere.mkdir()
    install = tmp_path / INSTALL
    install.parent.mkdir(parents=True)
    install.symlink_to(elsewhere, target_is_directory=True)
    server = ContentServer(chunks)
    try:
        result = get_depot(binary, tmp_path, [server])
    finally:
        server.close()
    assert "result 0" not in result.stdout, result.stdout + result.stderr
    assert server.served() == 0
    assert not any(elsewhere.iterdir())
    assert not any(path.is_file() for path in (tmp_path / "steamapps" / "downloading").rglob("*"))
