"""Halo 2 mode's dual wield over the network (port/linux/game/halo2/
h2_dual_wield.c, _distributed_message_h2_dual_wield): a client asks its host
to take the weapon nearby, or to drop its left one. The asks went as
datagrams, and a datagram says only the address it came from; emblems and
hit reports on the same switch are taken from a machine's stream alone for
that reason.

Now a client's ask goes over its stream, once, and the host takes a
client's entries from that machine's stream alone. The host's own table to
its clients is as it was.

The source is read: the host's check, and how each of the client's two
sends goes."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
NETWORK = (ROOT / "port/linux/game/network_distributed.c").read_text(encoding="utf-8")
DUAL = (ROOT / "port/linux/game/halo2/h2_dual_wield.c").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^(?:static )?[a-zA-Z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


def test_the_host_takes_a_clients_entries_from_its_stream_alone():
    check = ("case _distributed_message_h2_dual_wield: if (machine_index != NONE && !distributed_handling_stream_message) "
             "{ net_monitor_warning(_net_monitor_wrong_sender, header.type, size); return; } break;")
    assert NETWORK.count(check) == 1
    # (the check comes before the message is handled)
    assert NETWORK.index(check) < NETWORK.index("h2_dual_wield_network_handle(entries, header.count, machine_index);")


def test_a_clients_asks_go_over_its_stream():
    for name in ("dw_network_ask", "dw_network_ask_again"):
        body = function(DUAL, name)
        assert body.count("dw_net_send(") == 1
        assert "dw_net_send(&message, 1, _distributed_to_host_reliably);" in body
    # (nothing of the client's goes as a datagram)
    assert not re.search(r"dw_net_send\([^;]*_distributed_to_host\)", DUAL)
    # (and it is not sent again: the stream delivers it)
    assert re.search(r"DW_NET_ASK_UPDATES = 0,", DUAL)


def test_the_hosts_table_goes_as_before():
    assert ("dw_net_send(&message, count, checksum != dw_net.sent_checksum ? _distributed_to_clients_reliably : "
            "_distributed_to_clients);") in DUAL
