"""The host tells apart the machines of one address by their datagrams'
port (#2503), and takes a machine's datagrams from a port only once that
port proves its own (#2521).

A host in game takes each datagram (a client's game update, the distributed
netcode's data) as the machine's it came from. It found the machine by the
address alone, so with two machines of one address (a second game on the
host's own computer: the join rule drops a remote machine that shares a
remote machine's address) one's datagrams kept the other heard: a frozen
machine never reached the 15 second timeout. Then the first datagram from
any port of a machine's address took the port, and anything from it kept
the machine heard, so a forged source, or another device behind the same
carrier-grade NAT, could take a joining machine's port for good. Checked
here, with the lookup, the band, the take and the port note taken from
source/networking/network_server_manager.c and compiled with stand-ins:

- a port is a machine's only after five game updates in sequence from it
  (numbers from the machine's last up to the host's own count, and no more
  than 3 seconds of ticks behind it); junk from another port first never
  takes it;
- only updates in sequence keep a machine heard: junk to its port doesn't,
  and doesn't stop a router's port change; a frozen machine whose latest
  update is sent again from elsewhere is timed out once that number falls
  behind; a number that was good when it froze is not good 10 seconds on;
- a router that gives it another port: its datagrams move there once the
  old port has had nothing in sequence for a second, and it is never timed
  out; a second move waits ten seconds; a stray doesn't undo a move being
  proven; a new round proves a port again;
- the host's own machine and a second game on its address: each takes its
  own port, and once the second game freezes it times out; with the host's
  own game's port not known, neither takes one;
- without a port, the machine that isn't the host's own, as before.
"""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
MANAGER = (ROOT / "source" / "networking" / "network_server_manager.c").read_text(encoding="utf-8")
HANDLER = (ROOT / "source" / "networking" / "network_server_message_handler.c").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


PROGRAM = r"""
#include <stdio.h>
#include <string.h>
typedef int boolean;
typedef unsigned short word;
#define TRUE 1
#define FALSE 0
#define NONE -1
#define TICKS_PER_SECOND 30
#define NULL_MACHINE ((struct network_game_server_client_machine *)0)
#define MAXIMUM_NETWORK_MACHINE_COUNT 16
#define NETWORK_SERVER_MANAGER_FILE "network_server_manager.c"
#define CLIENT_UPDATE_SEQUENCE_NUMBER_MASK 0x7FFFFFFFUL
#define match_assert(file, line, x) do { if (!(x)) { printf("assert %d\n", line); } } while (0)
#define csmemset memset
#define network_event(...) (moves_logged++)
#define TIMEOUT 15000UL
static int moves_logged;
static unsigned long the_time;
static unsigned long system_milliseconds(void) { return the_time; }
struct network_connection { word datagram_port; };
struct network_game_client { struct network_connection connection; };
struct network_game_server_client_machine
{
	struct network_connection *connection;
	unsigned long last_received_update_sequence_number;
	unsigned long last_heard_time;
	short machine_index;
	boolean joined, virtual, local;
};
struct network_game_server
{
	struct network_game_server_client_machine client_machines[MAXIMUM_NETWORK_MACHINE_COUNT];
	long next_update_number;
};
static unsigned long network_game_server_client_machine_addresses[MAXIMUM_NETWORK_MACHINE_COUNT];
@STATE@
static struct network_game_client host_client;
static struct network_game_client *the_client = &host_client;
static struct network_game_client *global_network_game_client_get(void) { return the_client; }
static struct network_connection *network_game_client_get_connection(struct network_game_client *client) { return &client->connection; }
static word network_connection_get_datagram_port(struct network_connection *connection) { return connection ? connection->datagram_port : 0; }
static boolean network_game_server_client_machine_is_joined_to_game(struct network_game_server *s, struct network_game_server_client_machine *m) { (void)s; return m->joined; }
static boolean network_game_server_client_machine_is_virtual(struct network_game_server_client_machine *m) { return m->virtual; }
static boolean network_game_server_client_machine_is_local(struct network_game_server *s, struct network_game_server_client_machine *m) { (void)s; return m->local; }
struct network_game_server_client_machine *network_game_server_get_client_machine_at_datagram_source(
	struct network_game_server *server, unsigned long ip_address, word port);
@FUNCTIONS@
#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); return 1; } } while (0)
static struct network_game_server server;
static struct network_connection connections[MAXIMUM_NETWORK_MACHINE_COUNT];
/* the host's count of ticks at a time (30 a second, the round 33 s in),
and a client's update number then: the host's latest it has (over its
stream, once a second) */
static long ticks_at(unsigned long now) { return (long)(now * 30 / 1000) + 1000; }
static unsigned long echo_at(unsigned long now) { return (unsigned long)(ticks_at(now) - ticks_at(now) % 30); }
static void join(long i, unsigned long address, boolean local)
{
	memset(&server.client_machines[i], 0, sizeof(server.client_machines[i]));
	server.client_machines[i].connection = &connections[i];
	server.client_machines[i].machine_index = (short)i;
	server.client_machines[i].joined = TRUE;
	server.client_machines[i].local = local;
	network_game_server_client_machine_addresses[i] = address;
	network_game_server_forget_datagram_port(i);
}
static word port_of(long i) { return network_game_server_client_machine_datagram_ports[i]; }
/* the distributed netcode's data, as the handler takes it: the lookup alone */
static struct network_game_server_client_machine *data(unsigned long address, word port, unsigned long now)
{
	the_time = now;
	server.next_update_number = ticks_at(now);
	return network_game_server_get_client_machine_at_datagram_source(&server, address, port);
}
/* a game update, as the handler takes it: the lookup and the band, else the
take; then heard, noted, and its number kept */
static struct network_game_server_client_machine *update(unsigned long address, word port, unsigned long now,
	unsigned long number)
{
	struct network_game_server_client_machine *machine;

	the_time = now;
	server.next_update_number = ticks_at(now);
	machine = network_game_server_get_client_machine_at_datagram_source(&server, address, port);
	if (!machine)
		machine = network_game_server_take_datagram_port(&server, address, port, number);
	else if (!network_game_server_datagram_update_in_band(&server, machine, number))
		machine = NULL;
	if (machine)
	{
		machine->last_heard_time = now;
		network_game_server_note_datagram_port(&server, machine, port);
		if (number >= machine->last_received_update_sequence_number)
			machine->last_received_update_sequence_number = number;
	}
	return machine;
}
/* (signed: a datagram a moment after now was heard after now) */
static boolean silent(struct network_game_server_client_machine *m, unsigned long now) { return (long)(now - m->last_heard_time) > (long)TIMEOUT; }
static unsigned long junk(unsigned long i) { return (i * 2654435761UL) & 0x7FFFFFFFUL; }
int main(void)
{
	unsigned long address = 0x7F000001UL, lone = 0x0A000002UL, now, i;
	struct network_game_server_client_machine *host = &server.client_machines[0];
	struct network_game_server_client_machine *second = &server.client_machines[1];
	struct network_game_server_client_machine *machine = &server.client_machines[2];
	unsigned long dropped_at, moved_at;

	/* ---- the host's own machine (its game's client port 5151) and a second
	game on its address (another port, the client port being taken): each
	takes its own port with five updates, the host's own first */
	host_client.connection.datagram_port = 5151;
	join(0, address, TRUE);
	join(1, address, FALSE);
	dropped_at = 0;
	for (now = 0; now <= 30000 && !dropped_at; now += 100)
	{
		struct network_game_server_client_machine *taken = update(address, 5151, now, echo_at(now));

		CHECK(taken == host || (now < 400 && !taken));
		if (now <= 5000)
		{
			taken = update(address, 50123, now + 1, echo_at(now));
			CHECK(taken == second || (now < 400 && !taken));
		}
		/* (data only from a proven port) */
		CHECK(data(address, 50123, now + 2) == (now >= 400 && now <= 5000 ? second : port_of(1) == 50123 ? second : NULL_MACHINE));
		if (silent(second, now))
			dropped_at = now;
	}
	CHECK(port_of(0) == 5151 && port_of(1) == 50123);
	/* the second game froze at 5 s: timed out 15 seconds after its last */
	CHECK(second->last_heard_time == 5001);
	CHECK(dropped_at > 20000 && dropped_at <= 20100);
	/* a port of the address neither's datagrams came from: no machine's,
	and machines of a shared address never move */
	for (i = 0; i < 20; i++)
		CHECK(update(address, 40000, 30000 + i * 100, echo_at(30000 + i * 100)) == NULL_MACHINE);

	/* ---- the host's game's port not known: a port could be either's, so it
	is neither's, whichever comes first */
	host_client.connection.datagram_port = 0;
	join(0, address, TRUE);
	join(1, address, FALSE);
	for (now = 0; now <= 2000; now += 100)
	{
		CHECK(update(address, 5151, now, echo_at(now)) == NULL_MACHINE);
		CHECK(update(address, 50123, now, echo_at(now)) == NULL_MACHINE);
	}
	CHECK(port_of(0) == 0 && port_of(1) == 0);
	host_client.connection.datagram_port = 5151;

	/* ---- a machine joining, and junk sprayed at the host from another port
	of its address (a forged source, another device behind the same NAT)
	from before its first datagram, 100 a second: its own port is its after
	five updates, the sprayer's never, and the junk keeps nothing heard */
	join(2, lone, FALSE);
	moves_logged = 0;
	dropped_at = 0;
	for (now = 0, i = 0; now <= 40000 && !dropped_at; now += 10, i++)
	{
		CHECK(update(lone, 40404, now, junk(i)) == NULL_MACHINE);
		CHECK(data(lone, 40404, now) == NULL_MACHINE);
		/* (ten a second for 10 seconds, then it freezes) */
		if (now >= 200 && now <= 10000 && now % 100 == 0)
			CHECK(update(lone, 61000, now, echo_at(now)) == (now >= 600 ? machine : NULL_MACHINE));
		if (now > 600 && silent(machine, now))
			dropped_at = now;
	}
	CHECK(port_of(2) == 61000);
	CHECK(machine->last_heard_time == 10000);
	CHECK(dropped_at > 25000 && dropped_at <= 25010);
	CHECK(moves_logged == 0);

	/* ---- a router gives it another port at 5 s while junk keeps coming to
	the old port (forged): the junk isn't the machine heard, and the move
	happens a second after the old port's last update */
	join(2, lone, FALSE);
	moves_logged = 0;
	moved_at = 0;
	for (now = 0; now <= 30000; now += 100)
	{
		struct network_game_server_client_machine *taken;
		word port = now <= 5000 ? 61000 : 62000;

		CHECK(update(lone, 61000, now + 50, junk(now)) == NULL_MACHINE);
		/* (its number keeps up: the host's updates come over its stream) */
		taken = update(lone, port, now, echo_at(now));
		if (port == 62000 && !moved_at && taken)
			moved_at = now;
		CHECK(taken == machine || (now < 400) || (port == 62000 && !moved_at));
		CHECK(now < 400 || !silent(machine, now));
	}
	CHECK(moved_at == 6000);
	CHECK(port_of(2) == 62000);
	CHECK(moves_logged == 1);

	/* another move: not for ten seconds after the last */
	moved_at = 0;
	for (now = 30100; now <= 60000 && !moved_at; now += 100)
	{
		if (update(lone, 63000, now, echo_at(now)))
			moved_at = now;
	}
	/* (the last move was at 6000: a second's quiet from 30000 is enough) */
	CHECK(moved_at == 31000);
	join(2, lone, FALSE);
	for (now = 0; now <= 400; now += 100)
		update(lone, 61000, now, echo_at(now));
	CHECK(port_of(2) == 61000);
	moved_at = 0;
	for (now = 1500; now <= 30000 && !moved_at; now += 100)
	{
		if (update(lone, now < 3000 ? 62000 : 63000, now, echo_at(now)) && now >= 3000)
			moved_at = now;
	}
	/* (moved to 62000 at 1900, its fifth update; to 63000 ten seconds on) */
	CHECK(moved_at == 11900);
	CHECK(port_of(2) == 63000);

	/* ---- a frozen machine whose latest update another sends again from
	elsewhere, 10 a second (one that sees its datagrams): the number falls
	behind the host's count, and the machine is timed out */
	join(2, lone, FALSE);
	for (now = 0; now <= 5000; now += 100)
		update(lone, 61000, now, echo_at(now));
	CHECK(port_of(2) == 61000 && machine->last_received_update_sequence_number == echo_at(5000));
	dropped_at = 0;
	for (now = 5100; now <= 60000 && !dropped_at; now += 100)
	{
		update(lone, 40404, now, echo_at(5000));
		update(lone, 61000, now + 50, echo_at(5000));
		if (silent(machine, now))
			dropped_at = now;
	}
	CHECK(dropped_at > 0 && dropped_at <= 5000 + 3000 + TIMEOUT + 1000);

	/* a number that was good when it froze is not, 10 seconds on, from any
	port: the band doesn't grow while the machine is silent */
	join(2, lone, FALSE);
	for (now = 0; now <= 5000; now += 100)
		update(lone, 61000, now, echo_at(now));
	for (now = 15000; now <= 20000; now += 100)
	{
		CHECK(update(lone, 40404, now, echo_at(5000) + 1) == NULL_MACHINE);
		CHECK(update(lone, 61000, now + 50, echo_at(5000) + 1) == NULL_MACHINE);
	}
	CHECK(port_of(2) == 61000);
	/* (nor past the host's own count) */
	CHECK(update(lone, 61000, 20100, (unsigned long)ticks_at(20100) + 1) == NULL_MACHINE);

	/* ---- a move being proven isn't undone by a stray out of sequence, and
	updates going back don't count */
	join(2, lone, FALSE);
	for (now = 0; now <= 400; now += 100)
		update(lone, 61000, now, echo_at(now));
	CHECK(update(lone, 62000, 2000, echo_at(2000)) == NULL_MACHINE);
	CHECK(update(lone, 62000, 2100, echo_at(2100)) == NULL_MACHINE);
	CHECK(update(lone, 40404, 2150, 0x7FFFFFF0UL) == NULL_MACHINE);
	CHECK(update(lone, 62000, 2200, echo_at(2200) - 30) == NULL_MACHINE);
	CHECK(update(lone, 62000, 2300, echo_at(2300)) == NULL_MACHINE);
	CHECK(update(lone, 62000, 2400, echo_at(2400)) == NULL_MACHINE);
	CHECK(update(lone, 62000, 2500, echo_at(2500)) == machine);
	CHECK(port_of(2) == 62000);

	/* ---- a new round proves a port again: the host's numbers start at 0 */
	join(2, lone, FALSE);
	for (now = 0; now <= 400; now += 100)
		update(lone, 61000, now, echo_at(now));
	CHECK(update(lone, 62000, 1000, echo_at(1000)) == NULL_MACHINE);
	CHECK(network_game_server_datagram_port_moves[2].candidate_update_number == echo_at(1000));
	machine->last_received_update_sequence_number = 0;
	network_game_server_forget_datagram_port_candidate(2);
	CHECK(network_game_server_datagram_port_moves[2].candidate_port == 0);
	CHECK(network_game_server_datagram_port_moves[2].candidate_update_number == 0);
	CHECK(port_of(2) == 61000);

	/* ---- no port: the machine that isn't the host's own, as before */
	join(0, address, TRUE);
	join(1, address, FALSE);
	CHECK(network_game_server_get_client_machine_at_datagram_source(&server, address, 0) == second);
	CHECK(network_game_server_get_client_machine_at_address(&server, address) == second);
	CHECK(network_game_server_get_client_machine_at_address(&server, lone) == machine);

	/* a virtual machine (a Custom Edition client) of the address is never a
	datagram's; a machine that hasn't joined either */
	join(3, 0x0A000004UL, FALSE);
	server.client_machines[3].virtual = TRUE;
	join(4, 0x0A000005UL, FALSE);
	server.client_machines[4].joined = FALSE;
	for (now = 0; now <= 1000; now += 100)
	{
		CHECK(update(0x0A000004UL, 5151, now, echo_at(now)) == NULL_MACHINE);
		CHECK(update(0x0A000005UL, 5151, now, echo_at(now)) == NULL_MACHINE);
	}

	/* a dedicated server (no client of its own): two machines of an address
	each take a port */
	the_client = NULL;
	join(0, address, FALSE);
	join(1, address, FALSE);
	for (now = 0; now <= 1000; now += 100)
	{
		update(address, 5151, now, echo_at(now));
		update(address, 50123, now + 1, echo_at(now));
	}
	CHECK(port_of(0) == 5151 && port_of(1) == 50123);
	CHECK(update(address, 5151, 1100, echo_at(1100)) == &server.client_machines[0]);
	CHECK(update(address, 50123, 1100, echo_at(1100)) == &server.client_machines[1]);
	printf("ok\n");
	return 0;
}
"""


def compile_and_run(tmp_path, name, source):
    cc = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
    if not cc:
        pytest.skip("no C compiler")
    path = tmp_path / (name + ".c")
    path.write_text(source)
    binary = tmp_path / name
    subprocess.run([cc, "-std=gnu99", "-Wall", "-Wno-unused-function", "-Wno-unused-variable", str(path),
                    "-o", str(binary)], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0 and "ok" in result.stdout, result.stdout + result.stderr


def state():
    """the port note and the port move's state, as the manager has them"""
    start = MANAGER.index("static word network_game_server_client_machine_datagram_ports[")
    end = MANAGER.index("network_game_server_datagram_port_moves[MAXIMUM_NETWORK_MACHINE_COUNT];")
    return MANAGER[start:MANAGER.index("\n", end) + 1]


def test_machines_of_one_address_told_apart(tmp_path):
    functions = "\n".join(function(MANAGER, name) for name in (
        "network_game_server_forget_datagram_port_candidate",
        "network_game_server_forget_datagram_port",
        "network_game_server_get_client_machine_at_address",
        "network_game_server_get_client_machine_at_datagram_source",
        "network_game_server_datagram_update_in_band",
        "network_game_server_take_datagram_port",
        "network_game_server_note_datagram_port"))
    compile_and_run(tmp_path, "datagram_source",
                    PROGRAM.replace("@STATE@", state()).replace("@FUNCTIONS@", functions))


def test_datagrams_looked_up_with_their_port():
    """the game update and the distributed netcode's data both pass the
    datagram's port to the lookup"""
    handler = function(HANDLER, "network_game_server_handle_datagram")
    assert "network_game_server_get_client_machine_at_address(" not in handler
    assert handler.count("network_game_server_get_client_machine_at_datagram_source(") == 2
    assert len(re.findall(r"get_client_machine_at_datagram_source\(\s*server,\s*source_address->address\.long_words\[0\],"
                          r"\s*source_address->port\)", handler)) == 2


def test_game_update_proves_the_port():
    """a game update no machine's port matches goes to the take, with its
    update number; one from a machine's port counts only in band; the
    distributed netcode's data never takes a port or keeps a machine heard"""
    handler = function(HANDLER, "network_game_server_handle_datagram")
    assert handler.count("network_game_server_take_datagram_port(") == 1
    assert re.search(r"take_datagram_port\(\s*server,\s*source_address->address\.long_words\[0\],"
                     r"\s*source_address->port,\s*game_update\.update_number\)", handler)
    assert re.search(r"datagram_update_in_band\(\s*server, client_machine, game_update\.update_number\)", handler)
    data = handler[handler.index("case _message_type_data:"):]
    data = data[:data.index("break;")]
    assert "take_datagram_port" not in data
    assert "client_machine_heard" not in data
    assert "note_datagram_port" not in data


def test_new_round_proves_a_port_again():
    """the pregame's reset clears a port being proven with the update numbers"""
    reset = function(MANAGER, "network_game_server_reset_to_pregame")
    assert re.search(r"last_received_update_sequence_number = 0;\s*network_game_server_forget_datagram_port_candidate\(i\);",
                     reset)


def test_host_game_port_kept_from_bind():
    """the host's own game's datagram port: the computer's word for it, else
    the port its endpoint was bound to"""
    connection = (ROOT / "source" / "networking" / "network_connection.c").read_text(encoding="utf-8")
    getter = function(connection, "network_connection_get_datagram_port")
    assert "bound_datagram_port" in getter
    assert connection.count("&connection->bound_datagram_port") == 2
