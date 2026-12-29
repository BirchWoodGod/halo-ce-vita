"""Tests the dedicated server's GameSpy-style status queries and master
heartbeats (port/common/server/host/gamespy_listing.c) through
port/linux/host/tests/gamespy_harness.c, on the loopback address only: the two query
forms Halo Custom Edition 1.0.10's own server answers ("\\basic\\" and QR2's
FE FD 00), QR2's echo, and the heartbeats and challenge exchange with a
stand-in master (tools/gamespy_fake_master.py). No test reaches a real
master.
"""
import shutil
import socket
import subprocess
import sys
import threading
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))
from tools.gamespy_fake_master import (  # noqa: E402
    CAPTURED_CHALLENGE, CAPTURED_RESPONSE, FakeMaster, challenge_response, parse_pairs, parse_qr2_sections)

HARNESS_SOURCES = [ROOT / "port" / "linux" / "host" / "tests" / "gamespy_harness.c", ROOT / "port" / "common" / "server" / "host" / "gamespy_listing.c",
                   ROOT / "port" / "common" / "server" / "host" / "ce_transport.c", ROOT / "port" / "common" / "server" / "host" / "ce_messages.c",
                   ROOT / "port" / "linux" / "src" / "ce_wire.c"]
def compiler():
    for name in ("clang", "cc", "gcc"):
        path = shutil.which(name)
        if path:
            return path
    return None


@pytest.fixture(scope="module")
def harness(tmp_path_factory):
    if sys.platform == "win32":
        pytest.skip("the listing is the Linux server's (POSIX sockets)")
    cc = compiler()
    if not cc:
        pytest.skip("no C compiler")
    out = tmp_path_factory.mktemp("gamespy") / "gamespy_harness"
    subprocess.run([cc, "-std=gnu99", "-Wall", "-Wextra", "-Werror", "-O1", "-g", "-o", str(out),
                    *map(str, HARNESS_SOURCES), "-lpthread", "-lm"], check=True)
    return out


def free_udp_port():
    probe = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    probe.bind(("127.0.0.1", 0))
    port = probe.getsockname()[1]
    probe.close()
    return port


class Server:
    def __init__(self, harness, masters="", gamever="0.0.0-test", players=3, extra=()):
        # (the free port is let go before the harness binds it: with the tests
        # run in parallel, another's socket can take it first, so the harness
        # is started again on another free port when its bind is refused)
        for _ in range(20):
            self.port = free_udp_port()
            self.process = subprocess.Popen([str(harness), str(self.port), masters, gamever, str(players), *extra],
                                            stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
            line = self.process.stdout.readline().strip()
            if line == "started" or "in use" not in line:
                break
            self.process.wait(5)
            self.process.stdin.close()
            self.process.stdout.close()
        assert line == "started", line
        self.output = []
        self.reader = threading.Thread(target=self.read, daemon=True)
        self.reader.start()

    def read(self):
        for line in self.process.stdout:
            self.output.append(line.strip())

    def query(self, packet: bytes, timeout=2.0, tries=4) -> bytes:
        # (UDP: a busy CI machine can answer late or drop a datagram, so the
        # query is sent again, as a real browser would, before giving up)
        client = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        client.settimeout(timeout)
        try:
            for attempt in range(tries):
                client.sendto(packet, ("127.0.0.1", self.port))
                try:
                    return client.recvfrom(4096)[0]
                except TimeoutError:
                    if attempt == tries - 1:
                        raise
        finally:
            client.close()

    def send(self, text):
        self.process.stdin.write(text + "\n")
        self.process.stdin.flush()

    def stop(self):
        if self.process.poll() is None:
            self.process.stdin.close()
            self.process.wait(5)
        self.reader.join(2)


@pytest.fixture
def server(harness):
    started = Server(harness)
    yield started
    started.stop()


def test_map_names(harness):
    cases = {
        "levels\\test\\bloodgulch\\bloodgulch": "xbox_bloodgulch",
        "levels\\test\\putput\\putput": "xbox_putput",
        "timberland@ce": "timberland",
        "icefields@pc": "icefields",
        "phoenix3_15@md": "phoenix3_15",
    }
    for map_name, expected in cases.items():
        out = subprocess.run([str(harness), "map", map_name], capture_output=True, text=True, check=True)
        assert out.stdout.strip() == expected, map_name


@pytest.mark.parametrize("query", [b"\\basic\\", b"\\status\\", b"\\info\\", b"\\players\\", b"\\rules\\"])
def test_classic_query(server, query):
    reply = server.query(query)
    assert reply.startswith(b"\\")
    fields = reply.decode().split("\\")[1:]
    keys = parse_pairs(fields)
    assert keys["hostname"] == "[C] Test Server"  # (a backslash would end the value)
    assert keys["gamever"] == "0.0.0-test"
    assert keys["hostport"] == ""
    assert keys["maxplayers"] == "16"
    assert keys["password"] == "0"
    assert keys["mapname"] == "xbox_bloodgulch"
    assert keys["dedicated"] == "1"
    assert keys["gamemode"] == "openplaying"
    assert keys["numplayers"] == "3"
    assert keys["gametype"] == "Slayer"
    assert keys["teamplay"] == "1"
    assert keys["gamevariant"] == "Team Slayer"
    assert keys["fraglimit"] == "50"
    assert keys["player_flags"] == "1128271876,2" and keys["game_flags"] == "26"
    assert keys["bridge"] == "chupathingy"
    assert keys["bridge_version"] == "0.0.0-test"
    assert keys["chimera"] == "optional"
    assert keys["player_0"] == "Player1" and keys["ping_0"] == "" and keys["team_0"] == "0"
    assert keys["player_2"] == "Player3" and keys["score_2"] == "6" and keys["team_2"] == "0"
    assert "player_3" not in keys
    assert fields[-4:-2] == ["final", ""]
    assert keys["queryid"].endswith(".1")


def test_qr2_query(server):
    reply = server.query(b"\xfe\xfd\x00ABCD\xff\xff\xff")
    assert reply[:5] == b"\x00ABCD"
    keys, columns, rows, teams = parse_qr2_sections(reply[5:])
    assert keys["hostname"] == "[C] Test Server"
    assert keys["gamever"] == "0.0.0-test"
    assert keys["mapname"] == "xbox_bloodgulch"
    assert keys["numplayers"] == "3"
    assert keys["bridge"] == "chupathingy"
    assert list(keys)[:3] == ["hostname", "gamever", "hostport"]
    assert columns == ["player_", "score_", "ping_", "team_"]
    assert [row["player_"] for row in rows] == ["Player1", "Player2", "Player3"]
    assert rows[1] == {"player_": "Player2", "score_": "3", "ping_": "21", "team_": "1"}
    assert teams == b"\x00\x00team_t\x00score_t\x00\x00"
    # (the form with one more byte, as a client sent it too)
    assert server.query(b"\xfe\xfd\x00ABCD\xff\xff\xff\x01") == reply


def test_qr2_whole_sections_one_at_a_time(server):
    # (FF asks for a section whole, 00 leaves it out: FF 00 00 is the server's
    # keys alone, which once got no answer)
    full = server.query(b"\xfe\xfd\x00ABCD\xff\xff\xff")[5:]
    keys_end = full.index(b"player_\x00") - 2
    teams_start = len(full) - len(b"\x00\x00team_t\x00score_t\x00\x00")
    keys_only = server.query(b"\xfe\xfd\x00ABCD\xff\x00\x00")
    assert keys_only[:5] == b"\x00ABCD"
    assert keys_only[5:] == full[:keys_end]
    assert keys_only.endswith(b"\x00\x00")
    assert server.query(b"\xfe\xfd\x00ABCD\x00\xff\x00")[5:] == full[keys_end:teams_start]
    assert server.query(b"\xfe\xfd\x00ABCD\x00\x00\xff")[5:] == full[teams_start:]
    assert server.query(b"\xfe\xfd\x00ABCD\xff\xff\x00")[5:] == full[:teams_start]


def test_qr2_listed_keys_and_echo(server):
    # (keys asked for by number, as Custom Edition's server browser asks: the
    # values alone, in the query's order, as a Custom Edition 1.0.10 server
    # answers; an unknown key's value is empty)
    keys = bytes([1, 3, 4, 5, 6, 8, 10, 11, 19, 51, 54, 99])
    reply = server.query(b"\xfe\xfd\x00ABCD" + bytes([len(keys)]) + keys + b"\x00\x00")
    assert reply[:5] == b"\x00ABCD"
    assert reply[5:].split(b"\x00")[:-1] == [
        b"[C] Test Server", b"0.0.0-test", b"", b"xbox_bloodgulch", b"Slayer", b"3", b"16",
        b"openplaying", b"0", b"1", b"0", b""]
    # (the query a real Custom Edition 1.0.10 client's INTERNET list sent, byte
    # for byte: hostname, gamever, numplayers, maxplayers, mapname, gametype,
    # password, dedicated, game_classic, teamplay)
    reply = server.query(bytes.fromhex("fefd00c907b9010a0103080a05061333360c0000"))
    assert reply == (b"\x00\xc9\x07\xb9\x01[C] Test Server\x000.0.0-test\x003\x0016\x00xbox_bloodgulch\x00Slayer\x00"
                     b"0\x001\x000\x001\x00")
    # (and the players' numbers, a 2-byte count first; the teams' count: none)
    reply = server.query(b"\xfe\xfd\x00ABCD\x01\x08\x02\x15\x18\x01\x1c")
    assert reply == b"\x00ABCD3\x00\x00\x03Player1\x00\x00Player2\x0021\x00Player3\x0022\x00\x00\x00"
    # (the Rules panel's keys by number: player_flags, game_flags)
    assert server.query(b"\xfe\xfd\x00ABCD\x02\x34\x35\x00\x00") == b"\x00ABCD1128271876,2\x0026\x00"
    # (a list cut short: no answer)
    with pytest.raises(socket.timeout):
        server.query(b"\xfe\xfd\x00ABCD\x04hostname\x00\x00\x00", timeout=0.3)
    # (the echo a LAN browser broadcasts)
    assert server.query(b"\xfe\xfd\x02\x00\x00\x00\x00\x00") == b"\x05\x00\x00\x00\x00\x00"


def test_junk_gets_no_reply(server):
    for junk in (b"", b"\xfe", b"\xfe\xfd\x09ABCD", b"hello", b"\xfe\xfd\x00AB", b"\x00" * 64):
        with pytest.raises(socket.timeout):
            server.query(junk, timeout=0.3)
    # (still answering)
    assert server.query(b"\\basic\\").startswith(b"\\hostname\\")


def test_replies_to_one_address_are_limited(server):
    """A reply is many times its query's size, and a query's source address
    can be anyone's: one address is answered only a few times a second,
    however many queries name it, so the server can't be turned on it."""
    client = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    client.settimeout(0.5)
    try:
        for _ in range(40):
            client.sendto(b"\\status\\", ("127.0.0.1", server.port))
        replies = 0
        try:
            while True:
                client.recvfrom(4096)
                replies += 1
        except socket.timeout:
            pass
    finally:
        client.close()
    assert 1 <= replies <= 10, replies



def test_addresses_have_their_own_limit(harness):
    """Each address is counted by itself: two addresses taking turns get
    one address's replies a second each, and neither's count is the
    other's (an address can't use up a stranger's replies)."""
    first = 0x0100007F
    second = 0x0200007F
    out = subprocess.run([str(harness), "replies", "40", hex(first), hex(second)], capture_output=True, text=True,
                         check=True).stdout.split()
    assert out == ["6", "6"], out
    out = subprocess.run([str(harness), "replies", "40", hex(first)], capture_output=True, text=True,
                         check=True).stdout.split()
    assert out == ["6"], out
    # (sixteen addresses at once: each its own six)
    addresses = [hex(0x0A000001 + index) for index in range(16)]
    out = subprocess.run([str(harness), "replies", "160", *addresses], capture_output=True, text=True,
                         check=True).stdout.split()
    assert out == ["6"] * 16, out


def test_many_players(harness):
    started = Server(harness, players=36)
    try:
        reply = started.query(b"\xfe\xfd\x00WXYZ\xff\xff\xff")
        assert len(reply) <= 1400
        keys, _, rows, _ = parse_qr2_sections(reply[5:])
        assert keys["numplayers"] == "36"
        assert len(rows) == 32
    finally:
        started.stop()


def test_classic_query_on_a_full_server(harness):
    # (the classic form is one packet: with more players than fit, the rows
    # that fit are sent and the reply still ends as it should)
    started = Server(harness, players=32)
    try:
        reply = started.query(b"\\status\\", timeout=1.0, tries=2)
        assert len(reply) <= 1400
        fields = reply.decode().split("\\")[1:]
        keys = parse_pairs(fields)
        assert keys["numplayers"] == "32"
        assert keys["player_0"] == "Player1"
        rows = [key for key in keys if key.startswith("player_") and key != "player_flags"]
        assert 16 <= len(rows) < 32
        last = len(rows) - 1
        # (each row sent is whole)
        assert all(f"{column}_{last}" in keys for column in ("player", "score", "ping", "team"))
        assert fields[-4:-2] == ["final", ""]
        assert keys["queryid"].endswith(".1")
    finally:
        started.stop()


def test_master_exchange(harness):
    """The stand-in master's exchange: the first heartbeat (statechanged 3,
    gamename halom, every key), the challenge answered as Custom Edition's
    own server answers it, a changed state's heartbeat, and the last one."""
    master = FakeMaster().start()
    started = Server(harness, masters=f"127.0.0.1:{master.port}")
    try:
        assert master.wait_for(lambda m: m.heartbeats and m.responses)
        instance, keys, rows = master.heartbeats[0]
        assert keys["statechanged"] == "3"
        assert keys["gamename"] == "halom"
        assert keys["localport"] == str(started.port)
        assert keys["natneg"] == "0"
        assert keys["hostname"] == "[C] Test Server"
        assert keys["mapname"] == "xbox_bloodgulch"
        assert keys["bridge"] == "chupathingy"
        assert len(rows) == 3
        # (the answer matches what Custom Edition 1.0.10's server gave)
        assert master.responses[0] == (instance, CAPTURED_RESPONSE, True)
        started.send("change")
        assert master.wait_for(lambda m: any(k.get("statechanged") == "1" for _, k, _ in m.heartbeats))
        changed = [k for _, k, _ in master.heartbeats if k.get("statechanged") == "1"][-1]
        assert changed["mapname"] == "timberland"
        started.stop()
        assert master.wait_for(lambda m: any(k.get("statechanged") == "2" for _, k, _ in m.heartbeats))
        last = master.heartbeats[-1][1]
        assert last["statechanged"] == "2" and last["gamename"] == "halom" and "hostname" not in last
        assert any("a master listed the server" in line for line in started.output)
    finally:
        started.stop()
        master.close()


def test_masters_checked(harness):
    port = str(free_udp_port())
    for masters in ("host:0", "host:99999", ":27900", "a,b,c,d,e"):
        out = subprocess.run([str(harness), port, masters, "x", "0"], capture_output=True, text=True, input="")
        assert out.returncode == 1 and out.stdout.startswith("not started"), masters


def test_encipher_matches_capture():
    assert challenge_response(CAPTURED_CHALLENGE) == CAPTURED_RESPONSE
    # (a challenge from the real master (Custom Edition's, 20 characters):
    # its last group short, zero-filled and written whole, no '=')
    assert challenge_response(b"xSG7Cm6qc0632b5a08fe") == b"7yDP+7El21rL4jMZbxpiOCJ9sZ4A"


def test_rules_panel_flags_match_capture(harness):
    # (Custom Edition 1.0.10's own server, its built-in Slayer, answered a
    # status query with player_flags 1128271876,2 and game_flags 26)
    out = subprocess.run([str(harness), "statusflags"], capture_output=True, text=True, check=True).stdout.split("\n")
    assert out[0] == "1128271876,2 26"
    first = int(out[1].split(",")[0])
    # (friendly fire off clears bits 25 and 26; team balance sets bit 29)
    assert first == (1128271876 & ~(3 << 25)) | (1 << 29)
