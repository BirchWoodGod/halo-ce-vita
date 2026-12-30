"""Runs the C tests of the dedicated server's command lines, control API and
web admin page (server/tests/control_test.c: port/common/server/host/command_line.c,
server/platform/control_protocol.c and control_web.c, with Monocypher and
the page's files as tools/embed_webui.py embeds them) with the build
machine's C compiler, under AddressSanitizer and UndefinedBehaviorSanitizer
where it has them. The units have no SDL, socket or game dependency, so
they compile anywhere.

Then the console, control API and web page whole (server_control.c, in
server/tests/control_harness.c, a stand-in for the game's main thread),
driven over real sockets on the loopback address: the page's files and
headers, logins and sessions, CSRF, bearer tokens, the limits, the
console's sv_admin_* commands, and junk requests."""
import base64
import json
import os
import random
import re
import shutil
import socket
import subprocess
import sys
import threading
import time
from pathlib import Path

import pytest

from tools import fuzz_support  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))
from tools.embed_webui import generate as generate_webui  # noqa: E402

MONOCYPHER = ROOT / "port" / "third_party" / "monocypher" / "monocypher.c"
QRCODEGEN = ROOT / "port" / "third_party" / "qrcodegen"
MBEDTLS = ROOT / "port" / "third_party" / "mbedtls"
PLATFORM = ROOT / "server" / "platform"
SOURCES = [
    ROOT / "server" / "tests" / "control_test.c",
    ROOT / "port" / "common" / "server" / "host" / "command_line.c",
    ROOT / "port" / "common" / "server" / "host" / "server_config.c",
    ROOT / "port" / "linux" / "src" / "server_names.c",
    PLATFORM / "control_protocol.c",
    PLATFORM / "control_web.c",
    PLATFORM / "control_roles.c",
    PLATFORM / "control_accounts.c",
    PLATFORM / "control_link_protocol.c",
    MONOCYPHER,
    MONOCYPHER.parent / "monocypher-ed25519.c",
]
HARNESS_SOURCES = [
    ROOT / "server" / "tests" / "control_harness.c",
    ROOT / "port" / "common" / "server" / "host" / "command_line.c",
    PLATFORM / "server_control.c",
    PLATFORM / "server_terminal.c",
    PLATFORM / "server_roles.c",
    PLATFORM / "control_protocol.c",
    PLATFORM / "control_web.c",
    PLATFORM / "control_roles.c",
    PLATFORM / "control_accounts.c",
    PLATFORM / "control_tls.c",
    QRCODEGEN / "qrcodegen.c",
    MONOCYPHER,
]
SANITIZERS = ["-fsanitize=address,undefined", "-fno-sanitize-recover=all"]


def compiler():
    """Finds a C compiler on the build machine.

    Returns the path of clang, cc or gcc (the first found), or None.
    """
    for name in ("clang", "cc", "gcc"):
        path = shutil.which(name)
        if path:
            return path
    return None


_MBEDTLS_ARCHIVES = {}


def mbedtls_archive(cc, folder):
    """Mbed TLS's library as a static archive (built once a run, in folder):
    the accounts' TOTP (HMAC-SHA-1) and the control panel's TLS use it."""
    if cc not in _MBEDTLS_ARCHIVES:
        from tools.test_server_tls import build_mbedtls
        _MBEDTLS_ARCHIVES[cc] = build_mbedtls(cc, folder)
    return _MBEDTLS_ARCHIVES[cc]


def build(cc, binary, extra, sources=None, standard="c11"):
    """Compiles sources (the unit tests', by default) and the page's files
    into binary; the compiler's result."""
    webui = binary.parent / f"{binary.name}_webui.c"
    generate_webui(webui)
    archive = mbedtls_archive(cc, binary.parent / "mbedtls")
    return subprocess.run(
        [cc, f"-std={standard}", "-Wall", "-Wextra", "-Werror", "-O1", "-g", *extra,
         f"-I{ROOT / 'port' / 'third_party' / 'monocypher'}", f"-I{MBEDTLS / 'include'}", f"-I{QRCODEGEN}",
         *(str(source) for source in (sources or SOURCES)), str(webui), str(archive), "-o", str(binary),
         *(["-lpthread"] if sources else [])],
        capture_output=True, text=True,
    )


def build_sanitized(cc, binary, sources=None, standard="c11"):
    result = build(cc, binary, SANITIZERS, sources, standard)
    if result.returncode != 0:
        # (a compiler without the sanitizers' runtime: unsanitized)
        fuzz_support.fallback("no sanitizer runtime")
        result = build(cc, binary, [], sources, standard)
    assert result.returncode == 0, result.stdout + result.stderr


def test_server_control(tmp_path):
    """Builds the units with their tests, warnings as errors (sanitized if the
    compiler can), and runs them with a few thousand random inputs."""
    cc = compiler()
    if not cc:
        pytest.skip("no C compiler")
    binary = tmp_path / "control_test"
    build_sanitized(cc, binary)
    run = subprocess.run([str(binary), "5000"], capture_output=True, text=True)
    assert run.returncode == 0, run.stdout + run.stderr


def test_delta_only(tmp_path):
    """delta_only's decisions (server/platform/delta_only.c, its tests in
    server/tests/delta_only_test.c): Delta and unknown machines untouched,
    a Legacy one told and then dropped, the waits and the clock's wrap."""
    cc = compiler()
    if not cc:
        pytest.skip("no C compiler")
    binary = tmp_path / "delta_only_test"
    build_sanitized(cc, binary, [ROOT / "server" / "tests" / "delta_only_test.c", PLATFORM / "delta_only.c"])
    run = subprocess.run([str(binary)], capture_output=True, text=True)
    assert run.returncode == 0, run.stdout + run.stderr


def test_shared_ban_file(tmp_path):
    """The bans file several servers share (server/platform/server_ban_file.c,
    its tests in server/tests/ban_file_test.c): a ban one writes another
    finds, lifts, hand-written lines, and many writers at once."""
    cc = compiler()
    if not cc:
        pytest.skip("no C compiler")
    if sys.platform == "win32":
        pytest.skip("the test forks its writers")
    binary = tmp_path / "ban_file_test"
    build_sanitized(cc, binary, [ROOT / "server" / "tests" / "ban_file_test.c", PLATFORM / "server_ban_file.c", MONOCYPHER], "gnu11")
    run = subprocess.run([str(binary)], capture_output=True, text=True)
    assert run.returncode == 0, run.stdout + run.stderr


def test_join_history(tmp_path):
    """The join history's file (server/platform/server_joins.c, its tests in
    server/tests/joins_test.c): lines kept whole, the old ones dropped, and
    the lookups by name, hardware id, address and tag."""
    cc = compiler()
    if not cc:
        pytest.skip("no C compiler")
    binary = tmp_path / "joins_test"
    build_sanitized(cc, binary, [ROOT / "server" / "tests" / "joins_test.c", PLATFORM / "server_joins.c", MONOCYPHER], "gnu11")
    run = subprocess.run([str(binary)], capture_output=True, text=True)
    assert run.returncode == 0, run.stdout + run.stderr


# ---------- the console, control API and web page whole


@pytest.fixture(scope="module")
def harness_binary(tmp_path_factory):
    cc = compiler()
    if not cc:
        pytest.skip("no C compiler")
    if os.name != "posix":
        pytest.skip("the control unit is POSIX's")
    binary = tmp_path_factory.mktemp("harness") / "control_harness"
    build_sanitized(cc, binary, HARNESS_SOURCES, "gnu11")
    return binary


def wait_for_file_text(path, text, timeout=10):
    """Whether the file comes to hold the text within the timeout (a file
    the harness deletes and writes again may be missing for a moment)."""
    deadline = time.time() + timeout
    while time.time() < deadline:
        try:
            if text in path.read_text():
                return True
        except FileNotFoundError:
            pass
        time.sleep(0.02)
    return False


class Harness:
    """A running harness: its port, its output's lines (read as they come),
    the token it printed, and its console (standard input)."""

    def __init__(self, binary, data, listen="127.0.0.1", extra=None, expect="listen on"):
        data.mkdir(parents=True, exist_ok=True)
        with socket.socket() as probe:
            probe.bind(("127.0.0.1", 0))
            self.port = probe.getsockname()[1]
        # (listen None: HALO_DEDICATED_CONTROL not set, the default address;
        # a setting of its own: HALO_DEDICATED_CONTROL in extra)
        environment = {key: value for key, value in os.environ.items() if key != "HALO_DEDICATED_CONTROL"}
        environment.update(HARNESS_DATA=str(data), HALO_DEDICATED_CONSOLE="true", ASAN_OPTIONS="detect_leaks=0")
        if listen is not None:
            environment["HALO_DEDICATED_CONTROL"] = f"{listen}:{self.port}"
        environment.update(extra or {})
        self.process = subprocess.Popen([str(binary)], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                        stderr=subprocess.PIPE, env=environment, text=True)
        self.lines = []
        self.errors = []
        threading.Thread(target=self._read, args=(self.process.stdout, self.lines), daemon=True).start()
        threading.Thread(target=self._read, args=(self.process.stderr, self.errors), daemon=True).start()
        self.wait_for(expect)
        tokens = [line.strip() for line in self.lines if re.fullmatch(r"\s*chce_[0-9a-f]{64}\s*", line)]
        self.token = tokens[0] if tokens else None

    @staticmethod
    def _read(stream, lines):
        for line in stream:
            lines.append(line.rstrip("\n"))

    def wait_for(self, text, start=0, timeout=60):
        deadline = time.time() + timeout
        while time.time() < deadline:
            for line in self.lines[start:]:
                if text in line:
                    return line
            assert self.process.poll() is None, "\n".join(self.lines + self.errors)
            time.sleep(0.02)
        raise AssertionError(f"no {text!r} in:\n" + "\n".join(self.lines + self.errors))

    def console(self, line, until, timeout=60):
        start = len(self.lines)
        self.process.stdin.write(line + "\n")
        self.process.stdin.flush()
        self.wait_for(until, start, timeout)
        return self.lines[start:]

    def stop(self):
        alive = self.process.poll() is None
        self.process.terminate()
        self.process.wait(10)
        assert alive, "the harness died:\n" + "\n".join(self.errors[-40:])
        assert not any("Sanitizer" in line or "runtime error" in line for line in self.errors), \
            "\n".join(self.errors[-60:])


@pytest.fixture
def harness(harness_binary, tmp_path):
    running = Harness(harness_binary, tmp_path)
    yield running
    running.stop()


def raw(port, data, timeout=30):
    """Sends bytes as a request, its writing side closed after: the
    response's bytes."""
    with socket.create_connection(("127.0.0.1", port), timeout=timeout) as connection:
        connection.sendall(data)
        connection.shutdown(socket.SHUT_WR)
        chunks = []
        while True:
            chunk = connection.recv(65536)
            if not chunk:
                break
            chunks.append(chunk)
    return b"".join(chunks)


class Response:
    def __init__(self, data):
        head, _, self.body = data.partition(b"\r\n\r\n")
        lines = head.decode("latin-1").split("\r\n")
        self.status = int(lines[0].split()[1]) if lines[0] else 0
        self.headers = {}
        self.cookies = []
        for line in lines[1:]:
            name, _, value = line.partition(":")
            self.headers[name.strip().lower()] = value.strip()
            if name.strip().lower() == "set-cookie":
                self.cookies.append(value.strip())

    def json(self):
        return json.loads(self.body)

    @property
    def session(self):
        for cookie in self.cookies:
            match = re.match(r"chce_session=([0-9a-f]{64});", cookie)
            if match:
                return match.group(1)
        return None


def http(harness, method, path, headers=None, body=None):
    lines = [f"{method} {path} HTTP/1.1", f"Host: 127.0.0.1:{harness.port}"]
    payload = b""
    if body is not None:
        payload = (json.dumps(body) if not isinstance(body, (bytes, str)) else body)
        payload = payload.encode() if isinstance(payload, str) else payload
        lines.append("Content-Type: application/json")
        lines.append(f"Content-Length: {len(payload)}")
    for name, value in (headers or {}).items():
        lines.append(f"{name}: {value}")
    return Response(raw(harness.port, ("\r\n".join(lines) + "\r\n\r\n").encode() + payload))


def login(harness, token=None, headers=None):
    return http(harness, "POST", "/v1/login", dict({"Origin": f"http://127.0.0.1:{harness.port}"}, **(headers or {})),
                {"token": token or harness.token})


def test_web_files_and_headers(harness):
    """The page's files to anyone, each with the security headers; nothing
    else, by any path."""
    page = http(harness, "GET", "/")
    assert page.status == 200 and page.headers["content-type"].startswith("text/html")
    assert b'<script src="/app.js"' in page.body
    for response in (page, http(harness, "GET", "/v1/status"), http(harness, "GET", "/nothing")):
        csp = response.headers["content-security-policy"]
        assert "default-src 'self'" in csp and "script-src 'self'" in csp and "style-src 'self'" in csp
        assert "frame-ancestors 'none'" in csp and "unsafe" not in csp
        assert response.headers["x-frame-options"] == "DENY"
        assert response.headers["referrer-policy"] == "no-referrer"
        assert response.headers["cache-control"] == "no-store"
        assert response.headers["x-content-type-options"] == "nosniff"
    assert http(harness, "GET", "/index.html").body == page.body
    assert http(harness, "GET", "/app.js").headers["content-type"].startswith("text/javascript")
    assert http(harness, "GET", "/app.css").headers["content-type"].startswith("text/css")
    assert http(harness, "GET", "/icon.svg").headers["content-type"] == "image/svg+xml"
    for path in ("/../index.html", "/./index.html", "//index.html", "/index.html/", "/x/../app.js", "/INDEX.HTML",
                 "/control_credentials.txt", "/../control_credentials.txt", "/server_control.c", "/etc/passwd",
                 "/v1/../index.html", "/app.js.map"):
        response = http(harness, "GET", path)
        # (an API path's: not logged in)
        assert response.status == (401 if path.startswith("/v1/") else 404), path
        assert b"argon2id" not in response.body and b"<html" not in response.body
    for path in ("/%2e%2e/control_credentials.txt", "/..%2fcontrol_credentials.txt", "/index.html#x"):
        assert http(harness, "GET", path).status == 400, path
    assert http(harness, "POST", "/index.html", body={}).status == 405
    assert http(harness, "GET", "/", body="x").status == 400


def test_web_session_lifecycle(harness):
    """Log in, use the session, its CSRF token, log out; the cookie's flags;
    every command audited with the session's credential."""
    assert http(harness, "GET", "/v1/session").status == 401
    assert login(harness, "chce_" + "0" * 64).status == 401
    assert login(harness, "nonsense").status == 401
    response = login(harness)
    assert response.status == 200, response.body
    cookie = response.cookies[0]
    assert "HttpOnly" in cookie and "SameSite=Strict" in cookie and "Path=/" in cookie and "Secure" not in cookie
    session, csrf = response.session, response.json()["csrf"]
    assert session and re.fullmatch(r"[0-9a-f]{64}", csrf) and csrf != session
    assert response.json()["name"] == "admin"
    jar = {"Cookie": f"chce_session={session}"}
    assert http(harness, "GET", "/v1/session", jar).json()["csrf"] == csrf
    status = http(harness, "GET", "/v1/status", jar)
    assert status.status == 200 and status.json()["map"] == "bloodgulch"
    # (whether people can join, as the panel's Status shows it: states and a
    # port, never an address)
    reach = status.json()["reach"]
    assert reach["listing"] == "listed" and reach["nat"] == "open" and reach["port"] == 2302
    assert not re.search(r"\d+\.\d+\.\d+\.\d+", json.dumps(reach))
    for path in ("/v1/players", "/v1/evidence", "/v1/bans", "/v1/mapcycle", "/v1/maps", "/v1/log?since=0"):
        assert http(harness, "GET", path, jar).status == 200, path

    # a change: refused without the CSRF token, with a wrong one, from another
    # origin or site; done with it
    origin = {"Origin": f"http://127.0.0.1:{harness.port}"}
    kick = {"command": "sv_kick 1"}
    assert http(harness, "POST", "/v1/command", jar, kick).status == 403
    assert http(harness, "POST", "/v1/command", dict(jar, **{"X-CSRF-Token": "0" * 64}), kick).status == 403
    assert http(harness, "POST", "/v1/command", dict(jar, **{"X-CSRF-Token": session}), kick).status == 403
    good = dict(jar, **origin, **{"X-CSRF-Token": csrf})
    assert http(harness, "POST", "/v1/command", dict(good, Origin="http://evil.example"), kick).status == 403
    assert http(harness, "POST", "/v1/command", dict(good, Origin="null"), kick).status == 403
    assert http(harness, "POST", "/v1/command", dict(good, **{"Sec-Fetch-Site": "cross-site"}), kick).status == 403
    assert not any("sv_kick" in line for line in harness.lines)
    start = len(harness.lines)
    result = http(harness, "POST", "/v1/command", good, kick)
    assert result.status == 200 and result.json() == {"ok": True, "output": "ran sv_kick 1\n"}
    audit = harness.wait_for("sv_kick 1", start)
    assert re.fullmatch(r"audit: web admin [0-9a-f]{8}: sv_kick 1 \(owner 3ff\)", audit)
    assert harness.wait_for("web login: admin")

    # a login from another origin or site is refused (login CSRF)
    assert login(harness, headers={"Origin": "http://evil.example"}).status == 403
    assert login(harness, headers={"Sec-Fetch-Site": "cross-site"}).status == 403

    # over HTTPS (a reverse proxy says so): Secure
    secure = login(harness, headers={"X-Forwarded-Proto": "https"})
    assert secure.status == 200 and "; Secure" in secure.cookies[0]

    # logout: needs the CSRF token, clears the cookie, ends the session
    assert http(harness, "POST", "/v1/logout", jar, {}).status == 403
    out = http(harness, "POST", "/v1/logout", good, {})
    assert out.status == 200 and "Max-Age=0" in out.cookies[0]
    gone = http(harness, "GET", "/v1/status", jar)
    assert gone.status == 401 and "Max-Age=0" in gone.cookies[0]
    assert http(harness, "POST", "/v1/command", good, kick).status == 401
    harness.wait_for("web logout: admin")

    # scripts' bearer tokens work as before, with no CSRF token
    bearer = {"Authorization": f"Bearer {harness.token}"}
    assert http(harness, "GET", "/v1/status", bearer).status == 200
    start = len(harness.lines)
    assert http(harness, "POST", "/v1/command", bearer, {"command": "sv_name x"}).json()["ok"]
    assert re.fullmatch(r"audit: api admin [0-9a-f]{8}: sv_name x \(owner 3ff\)", harness.wait_for("sv_name x", start))
    assert http(harness, "GET", "/v1/session", bearer).status == 400
    # (the token never in the output, but where it was printed once)
    assert sum(harness.token in line for line in harness.lines) == 1


def test_web_login_limits(harness):
    """Wrong logins count as wrong tokens: five, and the address is refused;
    a session already made still works."""
    session = login(harness).session
    jar = {"Cookie": f"chce_session={session}"}
    for attempt in range(5):
        assert login(harness, "chce_" + f"{attempt:064x}").status == 401
    blocked = login(harness, "chce_" + "f" * 64)
    assert blocked.status == 429 and int(blocked.headers["retry-after"]) > 0
    assert http(harness, "GET", "/v1/status").status == 429
    assert http(harness, "GET", "/v1/status", jar).status == 200
    # (and the right token, checked right this run, still logs in)
    assert login(harness).status == 200
    harness.wait_for("a web login with a wrong token, from 127.0.0.1")


def test_admin_console(harness, tmp_path):
    """sv_admin_*: a token for each admin, rotated, taken out; the file
    keeps only hashes; a credential's sessions end with it."""
    credentials = tmp_path / "control_credentials.txt"
    assert len(re.findall(r"^v1 argon2id ", credentials.read_text(), re.M)) == 1
    output = harness.console("sv_admin_add ops", "can log in with it now")
    ops_token = next(line.strip() for line in output if re.fullmatch(r"\s*chce_[0-9a-f]{64}\s*", line))
    text = credentials.read_text()
    assert len(re.findall(r"^v1 argon2id ", text, re.M)) == 2 and ops_token not in text and harness.token not in text
    assert (credentials.stat().st_mode & 0o777) == 0o600
    assert "already" in "\n".join(harness.console("sv_admin_add ops", "already"))
    assert "a name is" in "\n".join(harness.console("sv_admin_add \"x\"", "a name is"))
    response = login(harness, ops_token)
    assert response.status == 200 and response.json()["name"] == "ops"
    jar = {"Cookie": f"chce_session={response.session}"}
    listing = "\n".join(harness.console("sv_admin_list", "web session"))
    assert re.search(r"ops\s+[0-9a-f]{8}\s+\(1 web session\)", listing)

    output = harness.console("sv_admin_rotate ops", "stop working now")
    new = next(line.strip() for line in output if re.fullmatch(r"\s*chce_[0-9a-f]{64}\s*", line))
    assert http(harness, "GET", "/v1/status", jar).status == 401
    assert login(harness, ops_token).status == 401
    assert login(harness, new).status == 200
    assert login(harness).status == 200

    harness.console("sv_admin_remove ops", "taken out")
    assert login(harness, new).status == 401
    assert len(re.findall(r"^v1 argon2id ", credentials.read_text(), re.M)) == 1
    assert "only credential" in "\n".join(harness.console("sv_admin_remove admin", "only credential"))
    assert login(harness).status == 200
    # (never the API's)
    bearer = {"Authorization": f"Bearer {harness.token}"}
    result = http(harness, "POST", "/v1/command", bearer, {"command": "sv_admin_add evil"})
    assert result.status == 403
    assert len(re.findall(r"^v1 argon2id ", credentials.read_text(), re.M)) == 1
    harness.wait_for("a credential taken out: ops")


def test_web_beyond_loopback_is_https(harness_binary, tmp_path):
    """Listening beyond the loopback address is HTTPS, its certificate's
    fingerprint printed; plain HTTP there is refused (TLS off) on a public
    address, and warned of on a private one."""
    running = Harness(harness_binary, tmp_path / "a", listen="0.0.0.0")
    try:
        assert running.wait_for("listen on 0.0.0.0")
        assert "(HTTPS;" in running.wait_for("listen on 0.0.0.0")
        assert running.wait_for("certificate's SHA-256 fingerprint is")
    finally:
        running.stop()
    refused = Harness(harness_binary, tmp_path / "b", listen="0.0.0.0", extra={"HALO_DEDICATED_CONTROL_TLS": "off"},
                      expect="control API is off")
    try:
        assert refused.wait_for("is a public address")
    finally:
        refused.stop()


def test_web_fuzz(harness):
    """Junk requests at the page's and the API's paths, with cookies, CSRF
    tokens and browsers' headers: answered or dropped, never a crash."""
    generator = random.Random(1234)
    session = login(harness).session
    paths = ["/", "/index.html", "/app.js", "/v1/login", "/v1/session", "/v1/logout", "/v1/command", "/v1/status",
             "/v1/log?since=1", "/../", "/v1/bans", "/v1/maps", "/" + "a" * 300]
    headers = ["Cookie: chce_session=" + session, "Cookie: chce_session=" + "0" * 64, "Cookie: a=b; chce_session=x",
               "X-CSRF-Token: " + "1" * 64, "X-CSRF-Token: x", "Origin: http://evil", "Origin: null",
               "Sec-Fetch-Site: cross-site", "X-Forwarded-Proto: https", "Forwarded: proto=https",
               "X-Background: 1", "Content-Type: application/json", "Content-Length: 5", "Authorization: Bearer x",
               "X-Forwarded-Host: " + "h" * 200, "Cookie: " + ";" * 100]
    bodies = [b"", b"{}", b'{"token": "chce_"}', b'{"command": "sv_kick 1"}', b'{"token": 1}', bytes(range(256))]
    for _ in range(400):
        lines = [f"{generator.choice(['GET', 'POST', 'PUT'])} {generator.choice(paths)} HTTP/1.1", "Host: x"]
        lines += generator.sample(headers, generator.randint(0, 5))
        data = ("\r\n".join(lines) + "\r\n\r\n").encode() + generator.choice(bodies)
        if generator.random() < 0.3:
            data = bytearray(data)
            for _ in range(generator.randint(1, 4)):
                data[generator.randrange(len(data))] = generator.randrange(256)
            data = bytes(data)
        if generator.random() < 0.2:
            data = data[:generator.randrange(len(data) + 1)]
        response = raw(harness.port, data)
        assert response == b"" or response.startswith(b"HTTP/1.1 ")
    assert http(harness, "GET", "/v1/status", {"Cookie": f"chce_session={session}"}).status == 200


def test_who_can_moderate(harness_binary, tmp_path):
    """sv_mod_list and GET /v1/moderators: everyone with a role here, from
    each place (moderators.txt, the panel's accounts, bound or not, the
    site's handles with the cap and the cache's state)."""
    data = tmp_path / "data"
    data.mkdir()
    (data / "moderators.txt").write_text("moderator " + "aa" * 32 + " Sarge\n")
    running = Harness(harness_binary, data, extra={"HARNESS_SITE_ROLES": "1"})
    try:
        origin = {"Origin": f"http://127.0.0.1:{running.port}"}
        setup = next(re.search(r"#setup=(\S+)", line).group(1) for line in running.lines if "#setup=" in line)
        assert http(running, "POST", "/v1/setup", origin,
                    {"code": setup, "user": "milenko", "password": "correct horse battery"}).status == 200
        response = http(running, "POST", "/v1/login", origin, {"user": "milenko", "password": "correct horse battery"})
        assert response.status == 200, response.body
        jar = dict(origin, **{"Cookie": f"chce_session={response.session}", "X-CSRF-Token": response.json()["csrf"]})
        # (the owner's account bound to player 1's game, key 11...11; an
        # invited moderator's account bound to none)
        assert http(running, "POST", "/v1/account/bind", jar, {"player": "1"}).status == 200
        deadline = time.time() + 30
        while http(running, "GET", "/v1/account/bind", jar).json().get("state") != "accepted":
            assert time.time() < deadline
            time.sleep(0.2)
        code = http(running, "POST", "/v1/accounts/invite", jar, {"role": "moderator"}).json()["code"]
        assert http(running, "POST", "/v1/invite", origin,
                    {"code": code, "user": "grif", "password": "orange team forever"}).status == 200

        listing = http(running, "GET", "/v1/moderators", jar).json()
        holders = {(entry["source"], entry["name"]): entry for entry in listing["holders"]}
        assert holders[("file", "Sarge")]["role"] == "moderator" and holders[("file", "Sarge")]["key"] == "aa" * 32
        assert holders[("account", "milenko")]["role"] == "owner"
        assert holders[("account", "milenko")]["key"] == "11" * 32
        assert holders[("account", "grif")]["role"] == "moderator" and holders[("account", "grif")]["key"] is None
        assert holders[("site", "alice")] == {"source": "site", "role": "moderator", "site_role": "moderator",
                                              "name": "alice", "keys": 2, "state": "cached"}
        assert holders[("site", "bob")]["role"] == "admin" and holders[("site", "bob")]["site_role"] == "owner"
        assert listing["count"] == 5 and listing["file_count"] == 1 and len(listing["moderators"]) == 1
        assert listing["site"]["state"] == "cached" and listing["site"]["role_cap"] == "admin"
        assert listing["site"]["expire_hours"] == 24 and 3500 <= listing["site"]["heard_seconds_ago"] <= 3700

        # (the console's, as text)
        text = "\n".join(running.console("sv_mod_list", "site roles:"))
        assert re.search(r"moderator\s+file\s+Sarge\s+a{64}", text)
        assert re.search(r"moderator\s+account\s+grif\s+\(the panel only: not bound to a game\)", text)
        assert re.search(r"admin\s+site\s+bob\s+1 game on the site; the site says owner; cached", text)
        assert "from the cache" in text and "hold 24 hours" in text

        # (a moderator's session may not read it)
        response = http(running, "POST", "/v1/login", origin, {"user": "grif", "password": "orange team forever"})
        grif = dict(origin, **{"Cookie": f"chce_session={response.session}"})
        assert http(running, "GET", "/v1/moderators", grif).status == 403
    finally:
        running.stop()


def test_people_makes_a_player_admin_in_one_click(harness_binary, tmp_path):
    """People lists the players in the game for the owner, and a player whose
    game proved who they are (a moderator key or a Delta profile) is made an
    admin or a moderator with one button: sv_mod_add with their number,
    after checking the same player is still at that number. A moderator's
    session may not run it."""
    page = (ROOT / "server" / "webui" / "index.html").read_text()
    script = (ROOT / "server" / "webui" / "app.js").read_text()
    people = page[page.index('data-panel="people"'):page.index('data-panel="audit"')]
    assert people.index('id="people-players"') < people.index("<h2>Accounts</h2>")
    assert 'id="people-players-body"' in people
    shown = script[script.index("function showPeoplePlayers(data)"):script.index("async function addModerator(")]
    assert "button('Make admin'" in shown and "button('Make moderator'" in shown
    assert "player.profile ? '@' + player.profile : player.moderator_key" in shown
    assert "if (signed) {" in shown and "await stillThere(player)" in shown
    assert "'sv_mod_add ' + player.number + ' ' + role" in shown
    load = script[script.index("async function loadPeople()"):script.index("function showPeoplePlayers(data)")]
    assert "$('people-players').hidden = !owner;" in load and "api('/v1/players')" in load
    running = Harness(harness_binary, tmp_path / "data", extra={"HARNESS_PLAYERS": "1"})
    try:
        owner, moderator = owner_and_moderator(running)
        players = http(running, "GET", "/v1/players", owner).json()["players"]
        signed = [player["number"] for player in players if player["profile"] or player["moderator_key"]]
        assert signed == [1, 2, 3]
        start = len(running.lines)
        response = http(running, "POST", "/v1/command", owner, {"command": "sv_mod_add 2 admin"})
        assert response.status == 200 and response.json()["ok"], response.body
        assert "sv_mod_add 2 admin" in running.wait_for("audit:", start)
        refused = http(running, "POST", "/v1/command", moderator, {"command": "sv_mod_add 2 admin"})
        assert refused.status == 403 or not refused.json()["ok"]
    finally:
        running.stop()


def test_first_run_setup(harness_binary, tmp_path):
    """A server started with no playlist for the first-run setup: the setup
    code is on the console and in control_setup_code.txt (its owner's alone),
    the server waits to host until an owner finishes the setup, and the file
    goes once the owner's account is made."""
    data = tmp_path / "data"
    running = Harness(harness_binary, data, extra={"HARNESS_SETUP_MODE": "1"})
    try:
        origin = {"Origin": f"http://127.0.0.1:{running.port}"}
        running.wait_for("harness: waiting 1")
        hello = http(running, "GET", "/v1/hello").json()
        assert hello["setup"] is True and hello["waiting"] is True
        code_file = data / "control_setup_code.txt"
        assert code_file.stat().st_mode & 0o777 == 0o600
        setup = next(re.search(r"#setup=(\S+)", line).group(1) for line in running.lines if "#setup=" in line)
        written = code_file.read_text()
        assert setup in written and f"#setup={setup}" in written
        assert not any(setup in line for line in running.lines if line.startswith("notice:"))
        # (a new code replaces the file's)
        running.console("sv_account_setup", "#setup=")
        setup = [re.search(r"#setup=(\S+)", line).group(1) for line in running.lines if "#setup=" in line][-1]
        # (the server prints the new code, then deletes the old file and
        # writes the new one: read it once it has the new code)
        assert wait_for_file_text(code_file, setup)
        # (not before there is an owner)
        assert http(running, "POST", "/v1/setup/start", origin, {}).status == 401
        owner, moderator = owner_and_moderator(running)
        assert not code_file.exists()
        hello = http(running, "GET", "/v1/hello").json()
        assert hello["setup"] is False and hello["waiting"] is True
        assert http(running, "POST", "/v1/setup/start", moderator, {}).status == 403
        assert "harness: waiting 0" not in running.lines
        response = http(running, "POST", "/v1/setup/start", owner, {})
        assert response.status == 200 and response.json()["message"] == "the server starts hosting"
        running.wait_for("harness: waiting 0")
        assert http(running, "GET", "/v1/hello").json()["waiting"] is False
        assert http(running, "POST", "/v1/setup/start", owner, {}).json()["message"] == "the server is hosting already"
        assert "setup start" in (data / "control_audit.log").read_text()
    finally:
        running.stop()


def test_setup_is_the_easy_path(harness_binary, tmp_path):
    """The defaults a new host meets: the setup link is printed with the SSH
    tunnel's command for a server elsewhere and says nothing of running
    out; a password of 8 characters is taken and one of 7 refused; a session
    lasts an evening (12 hours idle, a week at most)."""
    running = Harness(harness_binary, tmp_path / "data")
    try:
        origin = {"Origin": f"http://127.0.0.1:{running.port}"}
        setup = next(re.search(r"#setup=(\S+)", line).group(1) for line in running.lines if "#setup=" in line)
        printed = "\n".join(running.lines)
        assert f"ssh -N -L {running.port}:127.0.0.1:{running.port} you@your-server" in printed
        assert "24 hours" not in printed and "until" in printed
        short = http(running, "POST", "/v1/setup", origin, {"code": setup, "user": "host", "password": "seven77"})
        assert short.status == 400 and b"at least 8 characters" in short.body, short.body
        assert http(running, "POST", "/v1/setup", origin, {"code": setup, "user": "host", "password": "eight888"}).status == 200
        response = http(running, "POST", "/v1/login", origin, {"user": "host", "password": "eight888"})
        assert response.status == 200
        cookie = next(value for value in response.cookies if "chce_session=" in value)
        assert "Max-Age=604800" in cookie
        jar = {"Cookie": f"chce_session={response.session}"}
        assert http(running, "GET", "/v1/session", jar).json()["idle_seconds"] == 12 * 60 * 60
    finally:
        running.stop()
    web = (PLATFORM / "control_web.h").read_text()
    assert "CONTROL_WEB_IDLE_SECONDS = 12 * 60 * 60," in web and "CONTROL_WEB_LIFETIME_SECONDS = 7 * 24 * 60 * 60," in web
    # (HTTPS by itself only where the internet can reach: a public address,
    # or every address; never asked of a LAN's or Tailscale's)
    control = (PLATFORM / "server_control.c").read_text()
    assert "tls = !loopback && !address_private(&address);" in control
    assert "setup_expires" not in control
    # (the second factor's reminder: not on a panel reached on this machine)
    script = (ROOT / "server" / "webui" / "app.js").read_text()
    assert "['127.0.0.1', 'localhost', '[::1]'].includes(location.hostname)" in script
    page = (ROOT / "server" / "webui" / "index.html").read_text()
    assert 'minlength="12"' not in page and page.count('minlength="8"') == 2


def test_first_run_setup_without_a_browser(harness_binary, tmp_path):
    """A host with no browser ends the first-run wait with the command tool
    (cmd sv_setup_start, the kept token's request to /v1/setup/start); other
    commands go as before; and a lost owner's password is got back by
    deleting the accounts file: the next start prints a new setup link."""
    data = tmp_path / "data"
    running = Harness(harness_binary, data, extra={"HARNESS_SETUP_MODE": "1"})
    environment = dict(os.environ, HARNESS_DATA=str(data), ASAN_OPTIONS="detect_leaks=0")

    def tool(line):
        return subprocess.run([str(harness_binary), "cmd", line], capture_output=True, text=True, env=environment,
                              timeout=60)

    try:
        running.wait_for("harness: waiting 1")
        status = tool("sv_status")
        assert status.returncode == 0, status.stdout + status.stderr
        started = tool("sv_setup_start")
        assert started.returncode == 0 and "the server starts hosting" in started.stdout, started.stdout + started.stderr
        running.wait_for("harness: waiting 0")
        again = tool("sv_setup_start")
        assert again.returncode == 0 and "hosting already" in again.stdout
        # (the console's other commands stay the console's)
        refused = tool("sv_admin_add evil")
        assert refused.returncode != 0 and "evil" not in (data / "control_credentials.txt").read_text()
        assert "sv_admin_add works on the server's console only" in refused.stderr, refused.stderr
        assert "People tab" in tool("sv_account_list").stderr
        assert "setup start" in (data / "control_audit.log").read_text()
        owner_and_moderator(running)
        assert "milenko" in (data / "control_accounts.txt").read_text()
    finally:
        running.stop()
    (data / "control_accounts.txt").unlink()
    again = Harness(harness_binary, data)
    try:
        assert any("#setup=set_" in line for line in again.lines) or again.wait_for("#setup=set_")
        assert (data / "control_setup_code.txt").exists()
    finally:
        again.stop()


def test_setup_mode_with_an_owner_hosts_at_once(harness_binary, tmp_path):
    """A server with an owner already, started with no playlist, hosts at once;
    the console's sv_setup_start says it is not waiting."""
    data = tmp_path / "data"
    first = Harness(harness_binary, data, extra={"HARNESS_SETUP_MODE": "1"})
    try:
        owner_and_moderator(first)
    finally:
        first.stop()
    running = Harness(harness_binary, data, extra={"HARNESS_SETUP_MODE": "1"})
    try:
        assert http(running, "GET", "/v1/hello").json()["waiting"] is False
        assert "harness: waiting 1" not in running.lines
        assert not (data / "control_setup_code.txt").exists()
        assert "not waiting" in "\n".join(running.console("sv_setup_start", "not waiting"))
    finally:
        running.stop()


def test_default_panel_on_a_taken_port_keeps_running(harness_binary, tmp_path):
    """With HALO_DEDICATED_CONTROL not set, the panel is 127.0.0.1:8080's; when
    that port is taken, one line says so and the server keeps running."""
    holder = socket.socket()
    try:
        holder.bind(("127.0.0.1", 8080))
        holder.listen(1)
    except OSError:
        pass  # (taken already: the same test)
    try:
        running = Harness(harness_binary, tmp_path / "data", listen=None, expect="127.0.0.1:8080 is taken")
        try:
            running.console("help", "ran help")
            assert not (tmp_path / "data" / "control_setup_code.txt").exists()
        finally:
            running.stop()
    finally:
        holder.close()


def test_panel_off(harness_binary, tmp_path):
    """HALO_DEDICATED_CONTROL=off: no panel, no setup code, the console still."""
    running = Harness(harness_binary, tmp_path / "data", listen=None, extra={"HALO_DEDICATED_CONTROL": "off"},
                      expect="the console reads commands")
    try:
        running.console("help", "ran help")
        assert not any("listen on" in line for line in running.lines)
        assert not (tmp_path / "data" / "control_setup_code.txt").exists()
    finally:
        running.stop()


# ---------- what the permission table covers, logins, second factors, slow clients


def test_every_command_has_a_permission():
    """Each command in server_commands.c's table has a line in the permission
    table (control_roles.c): one left out would be the console's alone, so
    it is caught here instead of in a moderator's hands."""
    commands_source = (ROOT / "port" / "common" / "server" / "host" / "server_commands.c").read_text()
    table = commands_source[commands_source.index("static struct server_command const server_commands[] ="):]
    table = table[:table.index("\n};")]
    commands = re.findall(r'^\s*\{ "(\w+)",', table, re.M)
    roles_source = (PLATFORM / "control_roles.c").read_text()
    permissions = roles_source[roles_source.index("command_permissions[] ="):]
    permissions = permissions[:permissions.index("\n};")]
    listed = set(re.findall(r'\{ "(\w+)", CONTROL_PERMISSION_', permissions))
    assert len(commands) > 50 and "sv_welcome" in commands
    assert [name for name in commands if name not in listed] == []
    assert sorted(listed - set(commands)) == []


def test_help_and_start_up_name_game_types_and_playlists(harness):
    """A host looking for custom game types finds them: help has a task for
    game types and one for playlists, with their commands and their folders
    in the heading (the control API's own save commands in no list), and the
    start-up lines say where both live in the data folder."""
    source = (ROOT / "port" / "common" / "server" / "host" / "server_commands.c").read_text()
    table = source[source.index("static struct server_command const server_commands[] ="):]
    table = table[:table.index("\n};")]
    groups = dict(re.findall(r'^\t\{ "(\w+)", .*?(HELP_GROUP_\w+)', table, re.M | re.S))
    for name in ("sv_gametypes", "sv_gametype", "sv_gametype_new", "sv_gametype_set", "sv_gametype_delete"):
        assert groups[name] == "HELP_GROUP_GAMETYPES", name
    for name in ("sv_playlists", "sv_playlist_new", "sv_playlist_add", "sv_playlist_use", "sv_mapcycle_add"):
        assert groups[name] == "HELP_GROUP_PLAYLISTS", name
    assert groups["sv_gametype_save"] == groups["sv_playlist_save"] == "HELP_GROUP_HELP"
    assert groups["sv_map"] == "HELP_GROUP_MAPS" and groups["sv_steam_link"] == "HELP_GROUP_WORKSHOP"
    headings = source[source.index("help_groups[NUMBER_OF_HELP_GROUPS] ="):]
    headings = dict(re.findall(r'\{ "(\w+)", "([^"]+)" \}', headings[:headings.index("\n};")]))
    assert "admin/gametypes/" in headings["gametypes"] and "admin/playlists/" in headings["playlists"]
    # (every task the enum has is one help takes, and says it takes)
    enum = source[source.index("\tHELP_GROUP_HELP,"):source.index("NUMBER_OF_HELP_GROUPS")]
    assert len(re.findall(r"HELP_GROUP_\w+", enum)) == len(headings)
    harness.wait_for("Where things live, in the data folder:")
    assert "sv_gametype_new" in "\n".join(harness.lines)
    assert "admin/gametypes/<name>.toml" in harness.wait_for("Game types ")
    assert "admin/playlists/" in harness.wait_for("Playlists ")


def test_start_up_keeps_the_clients_lines_off_the_terminal(tmp_path):
    """The dedicated server keeps the game client's screen, Direct3D, audio,
    menu and HUD lines off its terminal (server_log_quiet.h), and only the
    server: the game's platform_log writes every line as before. The lines
    still reach the log file and the control panel."""
    cc = compiler()
    if not cc:
        pytest.skip("no C compiler")
    quiet = [
        "screen: 640x480 drawn at 640x480",
        "Direct3D: running without a window (nothing is displayed)",
        "renderer=none",
        'audio: the Xbox\'s HRTF (audio.spatial "headphones") on',
        "anti-aliasing: off",
        "gametypes folder: ~/.local/share/chupathingyce/gametypes",
        "menus: EDIT GAMETYPES opens the game type editor (3 handlers)",
        "menus: 752 widgets, 189 string lists and 53 bitmaps added to the map's 983 tags",
        "high-res hud: 77 of 199 bitmaps in this map (42 not in it)",
        "high-res text: 188 fields made ahead in 949 ms",
    ]
    kept = [
        "settings: wrote the defaults to ./config.toml",
        "logs folder: ./logs",
        "data root: .",
        "ChupathingyCE Dedicated Server 0.9.3a (release config) Linux x64",
        "OpenCE network version 41 (joins 11-45); Delta 1, wire chupa-45a",
        "dedicated: plays Halo: the playlist playlists/free_for_all.txt, 13 games; up to 16 players",
        "Internet play: hosting on UDP 2302",
        "Delta: the next games this machine hosts announce the usual number",
        "screens: not a prefix of ours",
        "",
    ]
    lines = quiet + kept
    program = tmp_path / "quiet.c"
    program.write_text(
        '#include <stdio.h>\n#include "server_log_quiet.h"\n'
        "static const char *const lines[] = {\n"
        + "".join("\t" + json.dumps(line) + ",\n" for line in lines)
        + "};\nint main(void)\n{\n\tunsigned index;\n"
        "\tfor (index = 0; index < sizeof(lines) / sizeof(lines[0]); index++)\n"
        '\t\tprintf("%d\\n", server_log_quiet(lines[index]));\n\treturn 0;\n}\n')
    binary = tmp_path / "quiet"
    result = subprocess.run([cc, "-std=c99", "-Wall", "-Wextra", "-Werror", f"-I{ROOT / 'port' / 'linux' / 'src'}",
                             str(program), "-o", str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout + result.stderr
    answers = subprocess.run([str(binary)], capture_output=True, text=True, check=True).stdout.split()
    assert answers == ["1"] * len(quiet) + ["0"] * len(kept)
    # (the terminal's write alone is gated, on the server alone; the log file
    # and the control panel's log take every line)
    source = (ROOT / "port" / "linux" / "src" / "xbox_kernel.c").read_text()
    body = source[source.index("void platform_log(const char *format, ...)\n{"):]
    body = body[:body.index("\n}\n")]
    gate = body.index("if (!server_log_quiet(buffer))")
    assert body.rindex("#ifdef HALO_SERVER", 0, gate) > body.rindex("#endif", 0, gate)
    assert body.index("fputs(buffer, stderr);") > gate
    assert body.count("server_log_quiet(") == 1
    assert body.index("server_control_log(buffer);") > body.index("fputs(buffer, stderr);")
    include = source.index('#include "server_log_quiet.h"')
    assert source[:include].endswith("#ifdef HALO_SERVER\n")


def test_the_page_has_a_game_types_tab_with_real_controls():
    """The control panel's Game types tab: a tab and a panel of its own
    (they were the last rows of Playlists), every element the script asks
    for by id is in the page, each setting's control comes from the field
    the API describes (kind, range, choices), and the tab can make, delete
    and import a game type. Patterns are ones a browser reads (a "-" in a
    class is escaped: the v flag refuses it bare, and the pattern is then
    not checked at all)."""
    page = (ROOT / "server" / "webui" / "index.html").read_text()
    script = (ROOT / "server" / "webui" / "app.js").read_text()
    ids = set(re.findall(r'\bid="([^"]+)"', page))
    asked = set(re.findall(r"\$\('([\w-]+)'\)", script))
    assert len(asked) > 100 and sorted(asked - ids) == []
    tabs = re.findall(r'role="tab" data-tab="(\w+)"', page)
    assert tabs.index("gametypes") == tabs.index("maps") + 1
    panels = re.findall(r'data-panel="(\w+)"', page)
    for tab in panels:
        assert re.search(rf"\b{tab}: load\w+,", script), tab
    panel = page[page.index('data-panel="gametypes"'):page.index('data-panel="settings"')]
    playlists = page[page.index('data-panel="playlists"'):page.index('data-panel="gametypes"')]
    for wanted in ("gametypes-body", "gametype-new-form", "gametype-import", 'type="file"', "gametype-fields",
                   "builtins-body"):
        assert wanted in panel and wanted not in playlists, wanted
    for pattern in re.findall(r'pattern="([^"]+)"', page):
        assert not re.search(r"[^\\\[]-\]", pattern), pattern
    for wanted in ("field.kind === 'boolean'", "field.kind === 'choice'", "field.minimum", "field.maximum",
                   "field.choices", "field.label", "'sv_gametype_set '", "'sv_gametype_delete '", "'sv_gametype_new '",
                   "kind: 'gametype'"):
        assert wanted in script, wanted
    # (the old editor: a raw key and a typed value)
    assert "gametype-key" not in page and "gametype-value" not in page


def test_the_panel_has_nine_tabs():
    """The control panel's tabs, nine on one line at 1280: Reports, Bans and
    History are Moderation's panels, Playlists is under Maps and Audit under
    Log. Each panel keeps its own role check (data-needs), and an old link
    to a panel (#bans) opens its tab."""
    page = (ROOT / "server" / "webui" / "index.html").read_text()
    script = (ROOT / "server" / "webui" / "app.js").read_text()
    tabs = re.findall(r'role="tab" data-tab="(\w+)"', page)
    assert tabs == ["status", "players", "moderation", "maps", "gametypes", "settings", "people", "log", "account"]
    sections = dict(re.findall(r'<section class="panel" data-panel="(\w+)"([^>]*)>', page))
    homes = {panel: (re.search(r'data-in="(\w+)"', rest) or [None, panel])[1] for panel, rest in sections.items()}
    assert set(homes.values()) == set(tabs)
    assert [panel for panel in sections if homes[panel] == "moderation"] == ["reports", "bans", "history"]
    assert [panel for panel in sections if homes[panel] == "maps"] == ["maps", "playlists"]
    assert [panel for panel in sections if homes[panel] == "log"] == ["log", "audit"]
    # (the role checks the old tabs had, on their panels)
    needs = {panel: re.search(r'data-needs="(\d+)"', rest) for panel, rest in sections.items()}
    assert {panel: int(found[1]) for panel, found in needs.items() if found} == \
        {"reports": 2, "history": 16, "playlists": 64}
    assert 'id="reports-badge"' in page[page.index('data-tab="moderation"'):page.index('data-tab="maps"')]
    select = script[script.index("  function select(name) {"):script.index("  function stopPolling()")]
    assert "panel.dataset.in" in select and "scrollIntoView" in select
    assert "panelsOf(name)" in select
    refresh = script[script.index("  async function refresh(background) {"):]
    assert "background ? panels.slice(0, 1) : panels" in refresh[:refresh.index("\n  }\n")]


def owner_and_moderator(running):
    """The first owner's account (milenko) and an invited moderator's (grif):
    each's request headers (cookie, CSRF token, origin)."""
    origin = {"Origin": f"http://127.0.0.1:{running.port}"}
    # (the newest code printed)
    setup = [re.search(r"#setup=(\S+)", line).group(1) for line in running.lines if "#setup=" in line][-1]
    assert http(running, "POST", "/v1/setup", origin,
                {"code": setup, "user": "milenko", "password": "correct horse battery"}).status == 200
    response = http(running, "POST", "/v1/login", origin, {"user": "milenko", "password": "correct horse battery"})
    assert response.status == 200, response.body
    owner = dict(origin, **{"Cookie": f"chce_session={response.session}", "X-CSRF-Token": response.json()["csrf"]})
    code = http(running, "POST", "/v1/accounts/invite", owner, {"role": "moderator"}).json()["code"]
    assert http(running, "POST", "/v1/invite", origin,
                {"code": code, "user": "grif", "password": "orange team forever"}).status == 200
    response = http(running, "POST", "/v1/login", origin, {"user": "grif", "password": "orange team forever"})
    assert response.status == 200, response.body
    moderator = dict(origin, **{"Cookie": f"chce_session={response.session}", "X-CSRF-Token": response.json()["csrf"]})
    return owner, moderator


def test_unlisted_commands_are_the_consoles(harness):
    """sv_welcome is a setting (an admin's, audited); a command the table does
    not know is refused to every role and token, never let through."""
    owner, moderator = owner_and_moderator(harness)
    assert http(harness, "POST", "/v1/command", moderator, {"command": "sv_welcome \"hi\""}).status == 403
    assert http(harness, "POST", "/v1/command", moderator, {"command": "sv_welcome"}).status == 200
    assert http(harness, "POST", "/v1/command", moderator, {"command": "sv_nothing"}).status == 403
    assert http(harness, "POST", "/v1/command", owner, {"command": "sv_nothing x"}).status == 403
    bearer = {"Authorization": f"Bearer {harness.token}"}
    assert http(harness, "POST", "/v1/command", bearer, {"command": "sv_nothing"}).status == 403
    assert http(harness, "POST", "/v1/query", bearer, {"command": "sv_nothing"}).status == 403
    start = len(harness.lines)
    assert http(harness, "POST", "/v1/command", owner, {"command": "sv_welcome \"hi\""}).json()["ok"]
    assert re.fullmatch(r"audit: web milenko [0-9a-f]{8}: sv_welcome \"hi\" \(owner [0-9a-f]+\)",
                        harness.wait_for("sv_welcome", start))
    assert not any("sv_nothing" in line for line in harness.lines)


def test_login_lockout_is_per_source(harness_binary, tmp_path):
    """Wrong passwords from one place (a client a trusted proxy names) do not
    keep the owner out from another; a wrong password for an account and
    for no account read the same."""
    running = Harness(harness_binary, tmp_path, extra={"HALO_DEDICATED_CONTROL_TRUSTED_PROXY": "127.0.0.1"})
    try:
        running.wait_for("trusts X-Forwarded-For from 1 reverse proxy")
        owner_and_moderator(running)
        origin = {"Origin": f"http://127.0.0.1:{running.port}"}
        attacker = dict(origin, **{"X-Forwarded-For": "198.51.100.1, 203.0.113.5"})
        wrongs = 0
        deadline = time.time() + 60
        while wrongs < 5:
            wrong = http(running, "POST", "/v1/login", attacker, {"user": "milenko", "password": f"guess {wrongs}"})
            if wrong.status == 429:
                # (an address with wrong tries lately leaves the last few checks
                # of the minute to everyone else: it waits for them)
                assert b"logins checked" in wrong.body and time.time() < deadline
                time.sleep(1)
                continue
            assert wrong.status == 401
            wrongs += 1
        assert http(running, "POST", "/v1/login", attacker,
                    {"user": "milenko", "password": "correct horse battery"}).status == 429
        # (the owner, elsewhere, and the proxy's own address, are not locked out)
        elsewhere = dict(origin, **{"X-Forwarded-For": "198.51.100.7"})
        assert http(running, "POST", "/v1/login", elsewhere,
                    {"user": "milenko", "password": "correct horse battery"}).status == 200
        assert http(running, "POST", "/v1/login", origin,
                    {"user": "milenko", "password": "correct horse battery"}).status == 200
        # (no account and a wrong password: the same answer)
        known = http(running, "POST", "/v1/login", dict(origin, **{"X-Forwarded-For": "2001:db8::9"}),
                     {"user": "milenko", "password": "nope nope nope"})
        unknown = http(running, "POST", "/v1/login", dict(origin, **{"X-Forwarded-For": "2001:db8::a"}),
                       {"user": "nobody", "password": "nope nope nope"})
        assert known.status == unknown.status == 401 and known.body == unknown.body
    finally:
        running.stop()


def test_forwarded_for_needs_a_trusted_proxy(harness):
    """With no trusted proxy, X-Forwarded-For is not believed: wrong logins
    count against the address that connected, whatever it says."""
    for attempt in range(5):
        response = login(harness, "chce_" + f"{attempt:064x}", {"X-Forwarded-For": f"203.0.113.{attempt + 1}"})
        assert response.status == 401
    assert login(harness, "chce_" + "f" * 64, {"X-Forwarded-For": "203.0.113.99"}).status == 429


def totp_code(secret, step):
    import base64
    import hashlib
    import hmac
    import struct
    key = base64.b32decode(secret + "=" * (-len(secret) % 8))
    digest = hmac.new(key, struct.pack(">Q", step), hashlib.sha1).digest()
    offset = digest[-1] & 15
    return f"{(struct.unpack('>I', digest[offset:offset + 4])[0] & 0x7FFFFFFF) % 1000000:06d}"


def test_second_factor_is_not_replaced_by_a_session(harness):
    """Once a second factor is on, a session alone cannot set up another: it
    is turned off first, with the password and a current code."""
    owner, _ = owner_and_moderator(harness)
    begun = http(harness, "POST", "/v1/account/totp/begin", owner, {})
    assert begun.status == 200
    code = totp_code(begun.json()["secret"], int(time.time()) // 30)
    assert http(harness, "POST", "/v1/account/totp/enable", owner, {"code": code}).status == 200
    assert http(harness, "POST", "/v1/account/totp/begin", owner, {}).status == 409
    assert http(harness, "POST", "/v1/account/totp/enable", owner, {"code": code}).status == 409


def test_slow_clients_do_not_hold_the_panel(harness):
    """Connections that send nothing are dropped within seconds, and when
    every slot is taken the oldest waiting one makes room: a real request
    is still answered."""
    idle = []
    try:
        for _ in range(24):
            idle.append(socket.create_connection(("127.0.0.1", harness.port), timeout=10))
        time.sleep(0.3)
        assert http(harness, "GET", "/v1/hello").status == 200
        last = idle[-1]
        started = time.time()
        assert last.recv(1) == b""
        assert time.time() - started < 8
    finally:
        for connection in idle:
            connection.close()


def test_listed_host_names_only(harness_binary, tmp_path):
    """HALO_DEDICATED_CONTROL_HOSTS: a request for another name (a page of
    another site whose name now points at this machine: DNS rebinding) is
    refused before anything else, a login too; the listed name and this
    machine's own (an SSH tunnel's) are answered."""
    running = Harness(harness_binary, tmp_path / "data", extra={"HALO_DEDICATED_CONTROL_HOSTS": "panel.example.org"})
    try:
        def request(host, path="/v1/hello", extra=""):
            return Response(raw(running.port, f"GET {path} HTTP/1.1\r\nHost: {host}\r\n{extra}\r\n".encode()))

        assert request("attacker.example:8080").status == 421
        assert request("panel.example.org.attacker.example").status == 421
        assert request("attacker.example", "/").status == 421
        # (an X-Forwarded-Host must be listed too)
        assert request(f"127.0.0.1:{running.port}", extra="X-Forwarded-Host: attacker.example\r\n").status == 421
        body = json.dumps({"user": "nobody", "password": "a long enough password"}).encode()
        refused = Response(raw(running.port, (f"POST /v1/login HTTP/1.1\r\nHost: attacker.example:{running.port}\r\n"
                                              f"Origin: http://attacker.example:{running.port}\r\n"
                                              "Content-Type: application/json\r\n"
                                              f"Content-Length: {len(body)}\r\n\r\n").encode() + body))
        assert refused.status == 421
        assert request("panel.example.org").status == 200
        assert request("PANEL.example.org:443", extra="X-Forwarded-Host: panel.example.org\r\n").status == 200
        assert request(f"127.0.0.1:{running.port}").status == 200
        assert request(f"localhost:{running.port}").status == 200
        assert login(running).status == 200
    finally:
        running.stop()


def test_session_password_checks_are_limited(harness):
    """A session's own password checked again (changing it, turning the
    second factor off) counts against the limits a login does: a stolen
    session guesses no faster than a stranger at the login, and after five
    wrong tries from the address, even the right password waits. (Each run
    is a fresh harness with its own data folder: the limits are in memory.
    An address with wrong tries lately leaves the last few checks of the
    minute to everyone else, as a login does, so a guess may first have to
    wait for one: that 429 is not the lockout.)"""
    _, moderator = owner_and_moderator(harness)
    wrongs = 0
    deadline = time.time() + 60
    while wrongs < 5:
        wrong = http(harness, "POST", "/v1/account/password", moderator,
                     {"password": f"guess number {wrongs}", "new_password": "a brand new password"})
        if wrong.status == 429:
            assert b"too many checks" in wrong.body and time.time() < deadline, wrong.body
            time.sleep(1)
            continue
        assert wrong.status == 403, (wrongs, wrong.body)
        wrongs += 1
    refused = http(harness, "POST", "/v1/account/password", moderator,
                   {"password": "orange team forever", "new_password": "a brand new password"})
    assert refused.status == 429 and b"wrong passwords" in refused.body, refused.body
    refused = http(harness, "POST", "/v1/account/totp/disable", moderator,
                   {"password": "orange team forever", "code": "123456"})
    assert refused.status == 429 and b"wrong passwords" in refused.body, refused.body


def test_the_page_has_one_second_factor_toggle():
    """My account's second factor is one box (its state), a QR code, and
    the recovery codes shown once; the login's code field takes a recovery
    code's length."""
    page = (ROOT / "server" / "webui" / "index.html").read_text()
    script = (ROOT / "server" / "webui" / "app.js").read_text()
    assert '<input type="checkbox" id="totp-toggle"> Authenticator app</label>' in page
    for name in ("totp-qr", "totp-enable-form", "totp-off-form", "totp-off-password", "totp-off-code",
                 "totp-recovery-list", "totp-recovery-copy", "totp-recovery-done", "totp-left"):
        assert f'id="{name}"' in page, name
    assert 'id="totp-begin"' not in page and 'id="totp-state"' not in page
    assert re.search(r'<input id="code" name="code" autocomplete="one-time-code" maxlength="20" hidden>', page)
    for name in ("totp-toggle", "totp-off-form", "totp-recovery-done", "totp-recovery-copy"):
        assert f"$('{name}').addEventListener(" in script, name
    assert "'/v1/account/totp/disable'" in script and "data.recovery_codes" in script
    assert "$('totp-toggle').checked = !!data.totp;" in script


def test_recovery_codes(harness_binary, tmp_path):
    """Turning the second factor on gives eight recovery codes, shown that
    once and kept as hashes. Each logs in once in a code's place (typed in
    any case, with or without its dashes), stays good across a restart, and
    turns the second factor off for someone whose phone is gone; turning it
    off forgets the rest."""
    data = tmp_path / "data"
    running = Harness(harness_binary, data)
    try:
        origin = {"Origin": f"http://127.0.0.1:{running.port}"}
        owner, _ = owner_and_moderator(running)
        assert http(running, "GET", "/v1/session", owner).json()["recovery_codes"] == 0
        secret = http(running, "POST", "/v1/account/totp/begin", owner, {}).json()["secret"]
        enabled = http(running, "POST", "/v1/account/totp/enable", owner,
                       {"code": totp_code(secret, int(time.time()) // 30)})
        codes = enabled.json()["recovery_codes"]
        assert len(codes) == 8 and len(set(codes)) == 8
        assert all(re.fullmatch(r"[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}", code) for code in codes)
        assert http(running, "GET", "/v1/session", owner).json()["recovery_codes"] == 8
        accounts = (data / "control_accounts.txt").read_text()
        line = next(line for line in accounts.splitlines() if line.startswith("v1 recovery "))
        assert len(line.split()) == 3 + 8
        assert not any(code in accounts or code.replace("-", "") in accounts for code in codes)

        def login(code):
            return http(running, "POST", "/v1/login", origin,
                        {"user": "milenko", "password": "correct horse battery", "code": code})

        assert login("").json()["need_code"] is True
        assert login(codes[0]).status == 200
        assert login(codes[1].upper().replace("-", "")).status == 200
        # (once)
        assert login(codes[0]).status == 401
        assert any("a web login with a recovery code: milenko" in line and "(6 left)" in line for line in running.lines)
        assert "recovery_code" in (data / "control_audit.log").read_text()
    finally:
        running.stop()
    running = Harness(harness_binary, data)
    try:
        origin = {"Origin": f"http://127.0.0.1:{running.port}"}
        assert not any("not one it takes" in line for line in running.lines)
        response = http(running, "POST", "/v1/login", origin,
                        {"user": "milenko", "password": "correct horse battery", "code": codes[2]})
        assert response.status == 200
        owner = {"Cookie": f"chce_session={response.session}", "X-CSRF-Token": response.json()["csrf"], **origin}
        assert http(running, "GET", "/v1/session", owner).json()["recovery_codes"] == 5
        # (the phone is gone: the password and a recovery code turn it off)
        off = http(running, "POST", "/v1/account/totp/disable", owner,
                   {"password": "correct horse battery", "code": codes[3]})
        assert off.status == 200, off.body
        assert "v1 recovery " not in (data / "control_accounts.txt").read_text()
        session = http(running, "GET", "/v1/session", owner).json()
        assert session["totp"] is False and session["recovery_codes"] == 0
        assert http(running, "POST", "/v1/login", origin,
                    {"user": "milenko", "password": "correct horse battery"}).status == 200
    finally:
        running.stop()


def test_second_factors_are_sealed_with_a_key_kept_elsewhere(harness_binary, tmp_path):
    """No key is made beside the accounts file (it would keep nobody out
    who can read the one): a second factor works without. A key the host
    set elsewhere (or an older server's control_totp.key) seals them, and
    with that key gone no new one is made: the server says so and account
    changes refuse."""
    def enroll(running):
        owner, _ = owner_and_moderator(running)
        secret = http(running, "POST", "/v1/account/totp/begin", owner, {}).json()["secret"]
        code = totp_code(secret, int(time.time()) // 30)
        assert http(running, "POST", "/v1/account/totp/enable", owner, {"code": code}).status == 200
        return secret

    plain = tmp_path / "plain"
    running = Harness(harness_binary, plain)
    try:
        assert not (plain / "control_totp.key").exists()
        enroll(running)
        assert not (plain / "control_totp.key").exists()
        assert (plain / "control_accounts.txt").stat().st_mode & 0o777 == 0o600
        assert not any("sealed" in line for line in running.lines)
    finally:
        running.stop()
    running = Harness(harness_binary, plain)
    try:
        assert not any("cannot be read" in line for line in running.lines)
        assert running.wait_for("accounts: 2 (1 owners)")
    finally:
        running.stop()
    # (an older server's key in the data folder: used as before)
    data = tmp_path / "data"
    data.mkdir()
    key = data / "control_totp.key"
    key.write_text("5a" * 32 + "\n")
    key.chmod(0o600)
    running = Harness(harness_binary, data)
    try:
        secret = enroll(running)
        accounts = (data / "control_accounts.txt").read_text()
        owner_line = next(line for line in accounts.splitlines() if line.startswith("v1 account "))
        assert owner_line.split(" ")[9].startswith("s")
        assert base64.b32decode(secret + "=" * (-len(secret) % 8)).hex() not in accounts
    finally:
        running.stop()
    key.unlink()
    running = Harness(harness_binary, data)
    try:
        assert any("cannot be read" in line for line in running.lines)
        assert not key.exists()
        assert (data / "control_accounts.txt").read_text() == accounts
    finally:
        running.stop()
    elsewhere = tmp_path / "secrets" / "totp.key"
    running = Harness(harness_binary, tmp_path / "data2", extra={"HALO_DEDICATED_CONTROL_TOTP_KEY_FILE": str(elsewhere)})
    try:
        assert any("cannot be read" in line for line in running.lines)
        assert not elsewhere.exists() and not (tmp_path / "data2" / "control_totp.key").exists()
    finally:
        running.stop()


def test_first_run_setup_shows_the_playlists_games(harness_binary, tmp_path):
    """The first-run setup lists the chosen playlist's games under its
    select, read with sv_playlist, and again when another is chosen."""
    page = (ROOT / "server" / "webui" / "index.html").read_text()
    script = (ROOT / "server" / "webui" / "app.js").read_text()
    form = page[page.index('id="first-run-form"'):page.index("</form>", page.index('id="first-run-form"'))]
    assert form.index('id="first-run-playlist"') < form.index('id="first-run-games"') < form.index('type="submit"')
    games = script[script.index("async function firstRunGames()"):]
    games = games[:games.index("\n  }\n")]
    assert "query('sv_playlist ' + name)" in games and "entry.game_type" in games and "entry.map" in games
    assert "$('first-run-playlist').addEventListener('change', firstRunGames);" in script
    assert script.index("firstRunGames();") < script.index("$('first-run-name').focus();")
    # (the read the list makes, as the owner's session makes it)
    data = tmp_path / "data"
    running = Harness(harness_binary, data, extra={"HARNESS_SETUP_MODE": "1"})
    try:
        owner, _ = owner_and_moderator(running)
        response = http(running, "POST", "/v1/query", owner, {"command": "sv_playlist team_slayer"})
        assert response.status == 200, response.body
        entries = response.json()["entries"]
        assert len(entries) == 6 and {entry["game_type"] for entry in entries} == {"team_slayer"}
        assert all(entry["map"] for entry in entries)
    finally:
        running.stop()
