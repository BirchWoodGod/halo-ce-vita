"""A dedicated server's log says how long each machine took to load a game's
map, from the start sent to the machines, then the whole wait and which
machine the others waited for (the server itself when it took longest), and
a machine left out of the game for still loading
(source/networking/network_server_manager.c, network_game_server_load_times_*).
Only a dedicated server times them, and nothing is sent between machines.

The functions are taken from the game's source and compiled with stand-ins
for the server, its machines and their players."""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SERVER = (ROOT / "source" / "networking" / "network_server_manager.c").read_text(encoding="utf-8")
BEGIN = "/* port: a dedicated server says in its log how long each machine took to"
END = "boolean network_game_server_start_network_game("


def load_times_block():
    start = SERVER.index(BEGIN)
    return SERVER[start:SERVER.index(END, start)]


HARNESS = r"""
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
typedef int boolean;
typedef float real;
#define TRUE 1
#define FALSE 0
#define NONE -1
enum { MAXIMUM_NETWORK_PLAYER_COUNT = 16, MAXIMUM_NETWORK_MACHINE_COUNT = 16, NETWORK_GAME_SERVER_NAME_TEXT_SIZE = 16 };
struct network_player { boolean valid; long machine_index; char name[12]; };
struct network_game { struct network_player players[MAXIMUM_NETWORK_PLAYER_COUNT]; };
struct network_game_server_client_machine { long machine_index; boolean local; };
struct network_game_server
{
	struct network_game game;
	struct network_game_server_client_machine client_machines[MAXIMUM_NETWORK_MACHINE_COUNT];
};
static unsigned long now = 5000;
static unsigned long system_milliseconds(void) { return now; }
static boolean network_player_is_valid(struct network_player const *player) { return player->valid; }
static void network_game_server_player_name_text(struct network_player const *player, char *text, long size)
{
	snprintf(text, (size_t)size, "%s", player->name);
}
static boolean network_game_server_client_machine_is_local(struct network_game_server *server,
	struct network_game_server_client_machine *machine)
{
	(void)server;
	return machine->local;
}
static char *csstrncpy(char *s1, char const *s2, unsigned long size)
{
	strncpy(s1, s2, size);
	return s1;
}
static void network_event(char *format, ...)
{
	va_list arguments;

	va_start(arguments, format);
	vprintf(format, arguments);
	va_end(arguments);
	printf("\n");
}

@BLOCK@

static struct network_game_server server;

static void player(long index, long machine_index, char const *name)
{
	server.game.players[index].valid = TRUE;
	server.game.players[index].machine_index = machine_index;
	snprintf(server.game.players[index].name, sizeof(server.game.players[index].name), "%s", name);
}

/* (times from the start, which begin sends) */
static unsigned long base;

static void begin(unsigned long at)
{
	now = base = at;
	network_game_server_load_times_start();
}

static void loaded(long machine_index, unsigned long at, long still_loading)
{
	now = base + at;
	network_game_server_load_times_machine_loaded(&server, &server.client_machines[machine_index], still_loading);
}

int main(int argc, char **argv)
{
	char const *which = argc > 1 ? argv[1] : "";
	long index;

	base = 5000;

	memset(&server, 0, sizeof(server));
	for (index = 0; index < MAXIMUM_NETWORK_MACHINE_COUNT; index++)
		server.client_machines[index].machine_index = index;
	server.client_machines[0].local = TRUE;
	player(0, 1, "Tester");
	player(1, 2, "Alpha");
	player(2, 2, "Bravo");

	if (!strcmp(which, "player_slowest"))
	{
		begin(5000);
		loaded(0, 400, 2);
		loaded(2, 2500, 1);
		loaded(1, 4200, 0);
		now = base + 4300;
		network_game_server_load_times_done(&server);
	}
	else if (!strcmp(which, "server_slowest"))
	{
		begin(5000);
		loaded(1, 1000, 1);
		loaded(0, 5000, 0);
		now = base + 5000;
		network_game_server_load_times_done(&server);
		/* the next game starts over */
		begin(60000);
		loaded(1, 700, 0);
		now = base + 700;
		network_game_server_load_times_done(&server);
	}
	else if (!strcmp(which, "left_out"))
	{
		begin(5000);
		loaded(1, 1000, 1);
		now = base + 61000;
		network_game_server_load_times_left_out(&server, 2);
		network_game_server_load_times_done(&server);
	}
	else if (!strcmp(which, "not_timed"))
	{
		/* (no start: not a dedicated server) */
		loaded(1, 1000, 0);
		network_game_server_load_times_left_out(&server, 2);
		network_game_server_load_times_done(&server);
	}
	return 0;
}
"""


@pytest.fixture(scope="module")
def harness(tmp_path_factory):
    cc = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
    if not cc:
        pytest.skip("no C compiler")
    folder = tmp_path_factory.mktemp("server_load_times")
    source = folder / "server_load_times.c"
    source.write_text(HARNESS.replace("@BLOCK@", load_times_block()), encoding="utf-8")
    binary = folder / "server_load_times"
    subprocess.run([cc, "-std=c99", "-O1", "-Wall", "-Wno-unused-function", "-o", str(binary), str(source)],
                   check=True)
    return binary


def run(harness, case):
    return subprocess.run([str(harness), case], capture_output=True, text=True, check=True).stdout.splitlines()


def test_each_machine_then_the_slowest_player(harness):
    assert run(harness, "player_slowest") == [
        "load times: the server loaded the map in 0.4 s",
        "load times: Alpha, Bravo (machine 2) loaded the map in 2.5 s",
        "load times: Tester (machine 1) loaded the map in 4.2 s, the last",
        "load times: the machines took 4.3 s to load (the slowest: Tester)",
    ]


def test_the_server_named_when_it_loaded_last(harness):
    assert run(harness, "server_slowest") == [
        "load times: Tester (machine 1) loaded the map in 1.0 s",
        "load times: the server loaded the map in 5.0 s, the last",
        "load times: the machines took 5.0 s to load (the slowest: the server)",
        "load times: Tester (machine 1) loaded the map in 0.7 s, the last",
        "load times: the machines took 0.7 s to load (the slowest: Tester)",
    ]


def test_a_machine_left_out(harness):
    assert run(harness, "left_out") == [
        "load times: Tester (machine 1) loaded the map in 1.0 s",
        "load times: Alpha, Bravo (machine 2) still hadn't loaded the map after 61.0 s: left out of the game",
        "load times: the machines took 61.0 s to load (the slowest: Tester)",
    ]


def test_nothing_said_unless_a_dedicated_server_timed_it(harness):
    assert run(harness, "not_timed") == []

