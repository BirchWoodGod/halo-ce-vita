"""Halo 2 mode's dual wield table (port/linux/game/halo2/h2_dual_wield.c): the
host's table of every unit's left weapon is one message, and a client takes
each message as the whole table (a unit it does not list lets its left weapon
go). So the distributed netcode never splits it across datagrams as it does
other messages of like entries; it goes whole in the next datagram instead.

These read the source."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DISTRIBUTED = ROOT / "port" / "linux" / "game" / "network_distributed.c"
DUAL_WIELD = ROOT / "port" / "linux" / "game" / "halo2" / "h2_dual_wield.c"


def read(path):
    return path.read_text(encoding="utf-8", errors="replace")


def test_the_table_is_never_split():
    text = read(DISTRIBUTED)
    send = text[text.index("void distributed_send(\n"):]
    send = send[:send.index("\n}\n")]
    clients = send[send.index("case _distributed_to_clients:"):send.index("case _distributed_to_clients_reliably:")]
    # (an entry size of 0: distributed_batch_add puts the message whole)
    assert "HALO2_ELSE(type == _distributed_message_h2_dual_wield ? 0 : distributed_entry_size(count, size), " \
        "distributed_entry_size(count, size))" in clients
    add = text[text.index("static void distributed_batch_add(\n"):]
    add = add[:add.index("\n}\n")]
    assert "if (!entry_size || !count || entries_size != count * entry_size)" in add


def test_the_whole_table_fits_a_datagram():
    text = read(DUAL_WIELD)
    entry = int(re.search(r"DW_NET_ENTRY_SIZE = (\d+)", text).group(1))
    entries = int(re.search(r"DW_NET_ENTRIES = (\d+)", text).group(1))
    datagram = int(re.search(r"DATAGRAM_MAXIMUM_SIZE = (\d+)",
                             read(ROOT / "source" / "networking" / "network_connection.h")).group(1))
    # (with room for the batch's and the message's headers)
    assert entry * entries + 128 <= datagram


def test_a_client_takes_a_message_as_the_whole_table():
    text = read(DUAL_WIELD)
    handle = text[text.index("void h2_dual_wield_network_handle("):]
    assert "entry[0] != DW_NET_HELD || !table" in handle
