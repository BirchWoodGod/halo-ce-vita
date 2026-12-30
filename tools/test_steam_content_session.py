"""Runs many Workshop downloads of the Steam content client
(port/linux/src/steam_content) in one go, the way the game asks for them,
on a stand-in CM (port/linux/tests/steam_content_session_test.c) that
counts its logons; the item details, the manifest and the chunks come
from a small server on 127.0.0.1 here (#4451).

- 200 items: one CM connection and one logon, the refresh token offered
  for renewal once, every item installed
- a refresh token Steam renews is stored, and the next logon uses it
- the kept connection lost partway: logged on again once, the rest go on
- a refused logon (EResult 5, or 84 for too many): one logon only, the
  items still queued fail at once with no logon of their own, and the
  next logon waits; EResult 84 (or 5 for a token that has worked) is
  "Steam busy" and keeps the sign-in

No network beyond 127.0.0.1.

SPDX-FileCopyrightText: Milenko x Horrible Dev
SPDX-License-Identifier: MIT
"""
import json
import os
import re
import subprocess
import sys
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))

from tools.test_steam_content import TESTS, build, compiler  # noqa: E402

MANIFEST = 4242


class ItemServer:
    """the details call (every item has MANIFEST), the manifest and the chunks in folder"""

    def __init__(self, folder):
        self.folder = Path(folder)
        self.details = 0
        self.lock = threading.Lock()
        server = self

        class Handler(BaseHTTPRequestHandler):
            protocol_version = "HTTP/1.1"

            def log_message(self, *args):
                pass

            def answer(self, status, body=b""):
                self.send_response(status)
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

            def do_POST(self):
                length = int(self.headers.get("Content-Length", "0"))
                self.rfile.read(length)
                with server.lock:
                    server.details += 1
                # (as Steam writes it: no spaces)
                body = json.dumps({"response": {"publishedfiledetails": [
                    {"result": 1, "consumer_app_id": 976730, "hcontent_file": str(MANIFEST)}]}},
                    separators=(",", ":")).encode()
                self.answer(200, body)

            def do_GET(self):
                if f"/depot/976730/manifest/{MANIFEST}/5" in self.path:
                    return self.answer(200, (server.folder / "manifest").read_bytes())
                name = self.path.rsplit("/", 1)[-1]
                path = server.folder / name
                if "/chunk/" in self.path and path.is_file():
                    return self.answer(200, path.read_bytes())
                self.answer(404)

        self.http = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        self.http.daemon_threads = True
        self.address = f"127.0.0.1:{self.http.server_address[1]}"
        self.thread = threading.Thread(target=self.http.serve_forever, daemon=True)
        self.thread.start()

    def close(self):
        self.http.shutdown()
        self.http.server_close()


@pytest.fixture(scope="module")
def driver(tmp_path_factory):
    cc = compiler()
    if not cc or os.name == "nt":
        pytest.skip("no POSIX C compiler")
    directory = tmp_path_factory.mktemp("session")
    binary = directory / "steam_content_session_test"
    build(cc, [TESTS / "steam_content_session_test.c"], binary, directory / "objects", [])
    served = directory / "served"
    served.mkdir()
    made = subprocess.run([str(binary), "make", str(served)], capture_output=True, text=True, cwd=TESTS, timeout=60)
    assert made.returncode == 0 and "made" in made.stdout, made.stdout + made.stderr
    return binary, served


def run(driver, tmp_path, count, mode):
    binary, served = driver
    data = tmp_path / "data"
    library = tmp_path / "library"
    data.mkdir()
    library.mkdir()
    server = ItemServer(served)
    try:
        result = subprocess.run([str(binary), "run", str(data), str(library), server.address, str(count), mode],
                                capture_output=True, text=True, timeout=300)
    finally:
        server.close()
    assert result.returncode == 0, result.stdout + result.stderr
    numbers = dict((name, int(value)) for name, value in re.findall(r"(\w+) (-?\d+)", result.stdout.splitlines()[0]))
    lines = dict(line.split(" ", 1) for line in result.stdout.splitlines()[1:] if " " in line)
    return numbers, lines, result, library, server


def test_many_items_one_logon(driver, tmp_path):
    """200 items: one connection, one logon, one renewal, all installed"""
    numbers, lines, result, library, server = run(driver, tmp_path, 200, "ok")
    assert numbers == {"connects": 1, "logons": 1, "renews": 1, "installed": 200, "failed": 0}, \
        result.stdout + result.stderr[-3000:]
    assert server.details == 200
    assert result.stderr.count("Steam: logging on") == 1
    for item in (1000, 1100, 1199):
        assert (library / f"steamapps/workshop/content/976730/{item}/maps/test.map").stat().st_size == 9000


def test_renewed_token_stored(driver, tmp_path):
    """Steam's new refresh token from the renewal replaces the stored one"""
    numbers, lines, result, _, _ = run(driver, tmp_path, 5, "rotate")
    assert numbers["logons"] == 1 and numbers["installed"] == 5, result.stdout + result.stderr[-3000:]
    assert lines["stored"] == "refresh-2"
    assert "the sign-in was renewed" in result.stderr


def test_program_store_keeps_the_token(driver, tmp_path):
    """the program's own secret store (Android's Keystore): the renewed token goes there, never in the file"""
    numbers, lines, result, _, _ = run(driver, tmp_path, 5, "store-ok")
    assert numbers["logons"] == 1 and numbers["installed"] == 5, result.stdout + result.stderr[-3000:]
    assert lines["store"] == "refresh-2"
    assert lines["stored"] == ""
    sign_in = (tmp_path / "data" / "steam_sign_in.txt").read_text()
    assert "store=system" in sign_in and "token=" not in sign_in


def test_program_store_refusing_keeps_nothing_new(driver, tmp_path):
    """a store that refuses: the renewed token isn't written to the file instead"""
    numbers, lines, result, _, _ = run(driver, tmp_path, 5, "store-refuse")
    assert numbers["installed"] == 5, result.stdout + result.stderr[-3000:]
    assert lines["store"] == "none"
    assert lines["stored"] == "refresh-1"
    assert "the test's store refused the sign-in; it isn't kept" in result.stderr


def test_lost_connection_logs_on_again(driver, tmp_path):
    """the kept connection lost at item 50: one logon more, with the renewed token, and the rest go on"""
    numbers, lines, result, _, _ = run(driver, tmp_path, 120, "drop")
    assert numbers == {"connects": 2, "logons": 2, "renews": 1, "installed": 120, "failed": 0}, \
        result.stdout + result.stderr[-3000:]
    assert lines["tokens"] == "refresh-1 refresh-2"
    assert lines["stored"] == "refresh-2"


@pytest.mark.parametrize("mode,word,linked", [("refuse5", "Sign in", "0"), ("refuse84", "Steam busy", "1")])
def test_refused_logon_stops_the_batch(driver, tmp_path, mode, word, linked):
    """a refused logon: no other one; the queued items fail at once; the next logon waits"""
    numbers, lines, result, _, server = run(driver, tmp_path, 40, mode)
    assert numbers["logons"] == 1 and numbers["installed"] == 0 and numbers["failed"] == 40, \
        result.stdout + result.stderr[-3000:]
    assert word in lines["errors"]
    # (only the first item asked for its details: the others never got that far)
    assert server.details <= 1
    assert lines["linked"].startswith(linked) and int(lines["linked"].split("rest ")[1]) >= 14
    assert "the next logon waits 15 min" in result.stderr


def test_refused_after_it_worked_is_busy(driver, tmp_path):
    """EResult 5 for a token that already logged on in this run is Steam's rest: the sign-in kept"""
    numbers, lines, result, _, _ = run(driver, tmp_path, 80, "drop-refuse")
    assert numbers["logons"] == 2 and numbers["installed"] == 49 and numbers["failed"] == 31, \
        result.stdout + result.stderr[-3000:]
    assert lines["errors"] == "[Steam busy]"
    assert lines["linked"].startswith("1")
