"""The Legacy wire: Halo 1 network games with Legacy (OpenCE) machines of
network 44, 45 and 46, on every pull request.

- every network game message encodes to the bytes upstream's table gives
  it (tools/test_network_messages.py, run here as a test);
- a game with each Legacy number, both ways (our client joining their host,
  with our built-in maximum and the published table's, and their client
  joining ours): the join request with its version word, the host's answer
  and the settings record, a game update each way, a chat line each way
  (UTF-8 where the join offered it), and the client's and host's leave, each
  message sent by the game's codec over a UDP socket on 127.0.0.1 and read
  back at the other end (tools/tests/legacy_wire_loopback.c);
- the host's reading of a join word there is still the game's
  (network_server_message_handler.c).

The rules alone are tools/test_opence_wire.py's, tools/test_opence_join_features.py's,
tools/test_opence_utf8_chat.py's and tools/test_legacy_table_alias.py's,
which run beside this in the same step (.github/actions/linux-tests). A
real OpenCE build against ours, on the maps, is the cross-play gate's (the
command repository's crossplay.yml, tools/crossplay_test.py).

Needs the build's compile commands (`python3 configure.py` first) and its
compiler; no game assets, nothing past the loopback address.

    python3 -m pytest -q tools/test_legacy_wire.py
"""

import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))

from tools import test_network_messages as messages  # noqa: E402

BUILD = os.environ.get("LEGACY_WIRE_BUILD", "macos" if sys.platform == "darwin" else "linux64")
SANITIZE = ["-fsanitize=address,undefined", "-fno-sanitize=alignment", "-fno-sanitize-recover=all",
            "-fno-omit-frame-pointer", "-O1", "-g"]
# (the message types the loopback test names, in network_messages.h's order)
NAMED = {4: "message_server_machine_accepted", 6: "message_server_game_settings_update",
         9: "message_server_graceful_game_exit_pregame", 12: "message_client_join_game_request",
         18: "message_client_graceful_game_exit_pregame", 20: "message_server_game_update",
         25: "message_client_game_update", 34: "message_client_graceful_game_exit_postgame"}
PORT_SOURCES = ["port/linux/game/network_rules.c", "source/networking/opence_wire.c",
                "port/linux/src/delta_chat_bridge.c", "port/linux/src/delta_chat.c",
                "port/linux/src/delta_chat_words.c", "port/linux/src/delta_wire.c", "port/linux/src/delta_peer.c",
                "port/third_party/monocypher/monocypher.c", "port/third_party/monocypher/monocypher-ed25519.c"]
PORT_FLAGS = ["-std=gnu11", "-w", "-D__HALO_LINUX_PLATFORM_H", "-include", "pthread.h",
              "-iquote", str(ROOT / "port/linux/include"), "-iquote", str(ROOT / "port/linux/src"),
              "-I", str(ROOT), "-I", str(ROOT / "port/linux/game"), "-I", str(ROOT / "port/third_party/monocypher")]


def build_ready():
    if not (ROOT / "build.ninja").is_file():
        return False
    try:
        messages.object_command(BUILD, messages.SOURCES[0])
    except (subprocess.CalledProcessError, OSError):
        return False
    return True


needs_build = pytest.mark.skipif(not build_ready() and not os.environ.get("LEGACY_WIRE_REQUIRED"),
                                 reason="no build.ninja for the build (python3 configure.py first)")


@needs_build
def test_messages_encode_as_upstreams():
    assert messages.run(BUILD, False)


def build_loopback(directory):
    names = messages.message_names()
    for index, name in NAMED.items():
        assert names[index] == name, f"network_messages.h moved {name}: tools/tests/legacy_wire_loopback.c's enum"
    objects = []
    for source in messages.SOURCES:
        output = directory / (Path(source).stem + ".o")
        subprocess.run(messages.compile_command(BUILD, source, output, {"flags": SANITIZE}), cwd=ROOT, check=True)
        objects.append(output)
    words, _ = messages.object_command(BUILD, "source/networking/network_messages.c")
    built = next(word for word in words if word.endswith("source/networking/network_messages.c"))
    sizes = directory / "network_messages_sizes.c"
    sizes.write_text(f'#include "{(ROOT / built).as_posix()}"\n'
                     "const int network_messages_test_sizes[] =\n{\n" +
                     "".join(f"\tsizeof({name}),\n" for name in names) + "};\n")
    output = directory / "network_messages.o"
    subprocess.run(messages.compile_command(BUILD, "source/networking/network_messages.c", output,
                                            {"source": str(sizes), "flags": SANITIZE}), cwd=ROOT, check=True)
    objects.append(output)
    cc = words[0]
    if Path(cc).name in ("ccache", "sccache"):
        cc = words[1]
    target = [word for word in words if word.startswith("--target=")]
    for source in PORT_SOURCES:
        output = directory / (Path(source).stem + "_port.o")
        subprocess.run([cc, *target, *SANITIZE, *PORT_FLAGS, "-c", str(ROOT / source), "-o", str(output)],
                       check=True)
        objects.append(output)
    binary = directory / "legacy_wire_loopback"
    subprocess.run([cc, *target, *SANITIZE, *PORT_FLAGS, "-Wall", "-Wno-unused-function",
                    str(ROOT / "tools/tests/legacy_wire_loopback.c"), *map(str, objects), "-lpthread",
                    "-o", str(binary)], check=True)
    return binary


@needs_build
def test_legacy_games_over_loopback():
    with tempfile.TemporaryDirectory() as directory:
        binary = build_loopback(Path(directory))
        environment = dict(os.environ, ASAN_OPTIONS="detect_leaks=0:abort_on_error=0")
        result = subprocess.run([str(binary)], capture_output=True, text=True, env=environment, timeout=120)
    output = result.stdout + result.stderr
    lines = result.stdout.splitlines()
    assert result.returncode == 0 and lines and lines[-1] == "0 failures", output
    # (every game played to its end: ours joining theirs 17 steps each,
    # theirs joining ours 16, and our host's 3 drops)
    games = {line.split(":")[0][3:] for line in lines if line.startswith("ok ")}
    for build in (44, 45, 46):
        assert f"Legacy {build} joins ours" in games, output
        for maximum in (45, 46):
            assert f"ours joins Legacy {build} (maximum {maximum})" in games, output
    assert sum(line.startswith("ok ") for line in lines) == 6 * 17 + 3 * 16 + 3, output


def test_host_reads_join_words_as_the_loopback_test():
    """the host handler's join word rule is the one legacy_wire_loopback.c
    plays (our_host_drops)"""
    handler = (ROOT / "source/networking/network_server_message_handler.c").read_text(encoding="latin-1")
    rule = re.search(r"static boolean network_game_server_join_word_dropped\(.*?\n\}", handler, re.S)
    assert rule, "network_game_server_join_word_dropped is gone: tools/tests/legacy_wire_loopback.c's our_host_drops"
    body = re.sub(r"\s+", " ", rule.group(0))
    assert "if (!network_rules_join_request_refused(announce, tail, tail_size)) return FALSE;" in body
    assert "if (!opence_wire_host_takes_features()) return TRUE;" in body
    assert "word = network_rules_join_request_word(announce, tail, tail_size);" in body
    assert "return word < 0 || !opence_wire_join_word_taken((unsigned)word, announce, 1);" in body
    game = (ROOT / "source/networking/opence_wire_game.c").read_text(encoding="latin-1")
    takes = re.search(r"int opence_wire_host_takes_features\(void\)\s*\{(.*?)\n\}", game, re.S).group(1)
    assert takes.strip() == "return opence_wire_host_reads_features();"
