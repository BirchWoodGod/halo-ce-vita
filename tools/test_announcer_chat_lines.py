"""The host repeats the announcer's multi-kills and sprees in everyone's chat
(network.chat_announcer, a dedicated server's chat_announcer), off by default.

The lines' functions are taken from port/linux/game/network_distributed.c and
compiled with stand-ins for the players and the chat; the hook's place in
game_engine.c and the setting's default are read from the source.

Based on work by Guven (OpenCE #880, #885), relicensed GPL-3.0 under the
12-05 grant."""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
DISTRIBUTED = (ROOT / "port" / "linux" / "game" / "network_distributed.c").read_text(encoding="utf-8")
ENGINE = (ROOT / "source" / "game" / "game_engine.c").read_text(encoding="utf-8")
CHAT = (ROOT / "port" / "linux" / "game" / "chat.c").read_text(encoding="utf-8")
CONFIG = (ROOT / "port" / "linux" / "src" / "port_config.c").read_text(encoding="utf-8")
SERVER_CONFIG = (ROOT / "port" / "common" / "server" / "host" / "server_config.c").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


HARNESS = r"""
#include <stdio.h>
#include <string.h>
#include <wchar.h>
typedef int boolean;
#define TRUE 1
#define FALSE 0
#define NONE -1
#define NUMBEROF(a) (sizeof(a) / sizeof((a)[0]))
#define HALO_PORT_CHAT
enum { _game_connection_local, _game_connection_network_client, _game_connection_network_server };
struct player_datum { wchar_t name[12]; };
static struct player_datum players[4];
static int connection = _game_connection_network_server;
static int announcer = 1;
static char said[16][64];
static int said_count;
static int game_connection(void) { return connection; }
static struct player_datum *player_get(long index) { return &players[index]; }
static char player_name_character_ascii(wchar_t character)
{
	if (character == 0x00FC)
		return 'u';
	return character >= 32 && character < 127 ? (char)character : '?';
}
static int chat_host_announce(char const *text)
{
	if (!announcer)
		return 0;
	snprintf(said[said_count++ % 16], 64, "%s", text);
	return 1;
}
@FUNCTIONS@
int main(void)
{
	short kills;

	wcscpy(players[0].name, L"Player1");
	wcscpy(players[1].name, L"G\x00FCven");
	distributed_announce_multiple_kills(0, 1);
	distributed_announce_multiple_kills(0, 2);
	distributed_announce_multiple_kills(1, 3);
	distributed_announce_multiple_kills(0, 4);
	distributed_announce_multiple_kills(0, 7);
	for (kills = 1; kills <= 20; kills++)
		distributed_announce_kills_in_a_row(0, kills);
	connection = _game_connection_network_client;
	distributed_announce_multiple_kills(0, 2);
	connection = _game_connection_network_server;
	distributed_announce_multiple_kills(NONE, 2);
	announcer = 0;
	distributed_announce_multiple_kills(0, 2);
	for (kills = 0; kills < said_count; kills++)
		printf("%s\n", said[kills]);
	return 0;
}
"""


@pytest.fixture(scope="module")
def lines(tmp_path_factory):
    compiler = shutil.which("cc") or shutil.which("clang")
    if not compiler:
        pytest.skip("no C compiler")
    names = ["distributed_multiple_kills_line", "distributed_kills_in_a_row_line", "distributed_kills_text",
        "distributed_announce_kills", "distributed_announce_multiple_kills", "distributed_announce_kills_in_a_row"]
    source = HARNESS.replace("@FUNCTIONS@", "\n".join(function(DISTRIBUTED, name) for name in names))
    folder = tmp_path_factory.mktemp("announcer")
    (folder / "test.c").write_text(source, encoding="utf-8")
    subprocess.run([compiler, "-std=c99", "-Wall", "-Werror", "-o", str(folder / "test"), str(folder / "test.c")],
        check=True)
    return subprocess.run([str(folder / "test")], check=True, capture_output=True, text=True).stdout.splitlines()


def test_the_announcer_names(lines):
    assert lines[:4] == [
        "Player1 got a Double Kill!",
        "Guven got a Triple Kill!",
        "Player1 got a Killtacular!",
        "Player1 got a Killtacular!",
    ]


def test_a_spree_at_five_and_a_riot_at_each_five_more(lines):
    assert lines[4:] == [
        "Player1 is on a Killing Spree!",
        "Player1 is Running Riot!",
        "Player1 is Running Riot!",
        "Player1 is Running Riot!",
    ]


def test_no_line_from_a_client_for_no_one_or_with_the_setting_off(lines):
    # (the three calls after the spree run say nothing)
    assert len(lines) == 8


def test_the_hook_is_where_the_announcer_chooses():
    killed = function(ENGINE, "game_engine_player_killed")
    hook = killed.index("distributed_announce_multiple_kills(")
    assert killed.index("_game_engine_message_ten_kills_in_a_row;") < hook < killed.index("game_show_score_extended(", hook)
    assert "distributed_announce_kills_in_a_row(" in killed[hook:]


def test_off_by_default_on_both_kinds_of_host():
    assert re.search(r'\{ "network\.chat_announcer", _config_boolean, "false"', CONFIG)
    assert '"chat_announcer", SERVER_FIELD_BOOLEAN' in SERVER_CONFIG
    announcer = function(CHAT, "chat_host_announcer")
    assert "return FALSE;" in announcer
    assert "chat_host_announcer() ?" in function(CHAT, "chat_host_announce")
