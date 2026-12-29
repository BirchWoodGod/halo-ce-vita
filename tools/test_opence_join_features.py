"""OpenCE's network version 45 and its optional features (halo_port_limits.h).

A host of 45 sets the advertisement's flag 0x08, and only to such a host does
an OpenCE client of 45 set feature bits (14 for UTF-8 chat, 15 for enemy
vehicle entry) in its join request's version word. This build plays enemy
vehicle entry and UTF-8 chat (the OpenCE compatibility wire,
source/networking/opence_wire.h; tools/test_opence_wire.py tests it), so:

- every host of ours sets the flag, through the wire alone (OpenCE's clients
  of 45 then offer their features);
- our join request carries the host's number alone to any host without the
  flag, which a host of 45 reads as a join with no features;
- a host of 45 is played by 44's layout, built in, with no table.

OpenCE's 46 hosts advertise 44 with the flags 0x08 and 0x10 (a roster
preview, and bit 13 of the join word for lobby status). Our hosts set 0x10
in the lobby alone (they answer no preview, which a client of 46 asks only
of a game under way) and take a word of 46 with lobby status as 45's
features and the lobby bit; our clients offer it to a host with 0x08 and
0x10, or one that advertises 46, and 45's features to 0x08 alone.

Needs a C compiler; no game assets.
"""

import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent

PROGRAM = r"""
#include "port/linux/include/halo_port_limits.h"
#include "port/linux/game/network_rules.h"
#include "port/linux/include/delta.h"
#include "source/networking/opence_wire.h"

#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(condition, text) do { if (!(condition)) { printf("FAIL: %s\n", text); failures++; } } while (0)

static int same_layout(unsigned a, unsigned b)
{
	struct network_rules_layout one, two;

	network_rules_layout(a, &one);
	network_rules_layout(b, &two);
	one.version = two.version = 0;
	return !memcmp(&one, &two, sizeof(one));
}

int main(void)
{
	unsigned char tail[512];
	unsigned version;

	CHECK(HALO_PORT_JOIN_FEATURES == (HALO_PORT_JOIN_UTF8 | HALO_PORT_JOIN_ENEMY_ENTRY), "this build offers what it plays");
	CHECK((HALO_PORT_JOIN_MASK & 0xFF) == 0 && (HALO_PORT_JOIN_MASK & 45) == 0, "feature bits overlap the number");
	CHECK(HALO_PORT_JOIN_VERSION(45 | HALO_PORT_JOIN_MASK) == 45, "an extended 45 is not 45");
	CHECK(HALO_PORT_JOIN_VERSION(45 | HALO_PORT_JOIN_UTF8) == 45, "45 with chat is not 45");
	CHECK(HALO_PORT_JOIN_VERSION(44 | HALO_PORT_JOIN_UTF8) != 44, "an extended 44 taken as 44");
	CHECK(HALO_PORT_ADVERTISED_CAPABILITIES_FLAG != HALO_PORT_ADVERTISED_DISTRIBUTED_FLAG &&
		HALO_PORT_ADVERTISED_CAPABILITIES_FLAG != HALO_PORT_ADVERTISED_IN_PROGRESS_FLAG &&
		HALO_PORT_ADVERTISED_CAPABILITIES_FLAG != HALO_PORT_ADVERTISED_DEDICATED_FLAG &&
		HALO_PORT_ADVERTISED_CAPABILITIES_FLAG != DELTA_ADVERTISED_FLAG, "the flag is one of ours");
	/* (a client of 45 is joined by the client's window as it is) */
	CHECK(HALO_PORT_NETWORK_VERSION_MAXIMUM >= 45, "a host of 45 is not joined");
	for (version = 42; version <= 46; version++)
	{
		int extra = network_rules_join_request_tail(version, tail, (int)sizeof(tail));
		unsigned word;

		CHECK(extra == 236, "the join request's length");
		if (extra != 236)
			continue;
		word = (unsigned)tail[234] << 8 | tail[235];
		CHECK(word == version, "the join word is not the host's number");
		CHECK(!(word & HALO_PORT_JOIN_MASK), "the join word offers a feature");
		CHECK(HALO_PORT_JOIN_VERSION(word) == version, "a host of 45 reads another number");
	}
	/* (OpenCE's 46: the flag and bit are theirs alone, and never offered) */
	CHECK(HALO_PORT_ADVERTISED_PREVIEW_FLAG == 0x10 && HALO_PORT_JOIN_LOBBY == 0x2000, "46's flag or bit moved");
	CHECK(!(HALO_PORT_ADVERTISED_PREVIEW_FLAG & (HALO_PORT_ADVERTISED_DISTRIBUTED_FLAG |
		HALO_PORT_ADVERTISED_IN_PROGRESS_FLAG | HALO_PORT_ADVERTISED_DEDICATED_FLAG |
		HALO_PORT_ADVERTISED_CAPABILITIES_FLAG | DELTA_ADVERTISED_FLAG)), "the preview flag is one of ours");
	CHECK(!(HALO_PORT_JOIN_FEATURES & HALO_PORT_JOIN_LOBBY), "lobby status among the round's features");
	CHECK(opence_wire_join_word(44, 1, 0x01 | 0x08 | 0x10, 46) == (46 | HALO_PORT_JOIN_FEATURES | HALO_PORT_JOIN_LOBBY),
		"a 46 host advertising 44 is not offered 46 with lobby status");
	CHECK(opence_wire_join_word(46, 1, 0x01 | 0x08 | 0x10, 46) == (46 | HALO_PORT_JOIN_FEATURES | HALO_PORT_JOIN_LOBBY),
		"a 46 host advertising 46 is not offered 46 with lobby status");
	CHECK(opence_wire_join_word(44, 1, 0x01 | 0x08, 46) == (45 | HALO_PORT_JOIN_FEATURES),
		"a 45 host is not offered 45");
	CHECK(opence_wire_join_word(46, 1, 0x01 | 0x10, 46) == 46, "a host without 0x08 gets features");
	CHECK(opence_wire_join_word_taken(46 | HALO_PORT_JOIN_LOBBY | HALO_PORT_JOIN_UTF8 | HALO_PORT_JOIN_ENEMY_ENTRY,
		44, 1), "a host of ours turns away a 46 client's word with lobby status");
	CHECK(opence_wire_join_word_taken(45 | HALO_PORT_JOIN_UTF8 | HALO_PORT_JOIN_ENEMY_ENTRY, 44, 1),
		"a host of ours turns away a 46 client's word to it");
	CHECK(same_layout(45, 44), "45 is not 44's layout");
	CHECK(same_layout(46, 44), "46 (presumed) is not 44's layout");
	printf("%d failures\n", failures);
	return failures != 0;
}
"""


def test_join_word_and_layout_of_45(tmp_path):
    cc = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
    if not cc:
        pytest.skip("no C compiler")
    source = tmp_path / "opence_45.c"
    source.write_text(PROGRAM)
    binary = tmp_path / "opence_45"
    subprocess.run([cc, "-std=c11", "-Wall", "-I", str(ROOT), "-I", str(ROOT / "port/linux/game"), str(source),
                    str(ROOT / "port/linux/game/network_rules.c"), str(ROOT / "source/networking/opence_wire.c"),
                    "-o", str(binary)], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout


def code_files():
    for folder in ("source", "port/common", "port/linux/src", "port/linux/game", "port/linux/include"):
        for path in (ROOT / folder).rglob("*"):
            if path.suffix in (".c", ".h", ".inl", ".cpp") and path.is_file():
                yield path


# the OpenCE compatibility wire: the one place besides halo_port_limits.h
# that names the flag and the feature bits
COMPAT_WIRE = {"source/networking/opence_wire.c", "source/networking/opence_wire.h",
               "source/networking/opence_wire_game.c"}


def test_only_the_wire_offers_the_features():
    """the flag and the feature bits are named in halo_port_limits.h and the
    OpenCE compatibility wire alone: nothing else sets the flag in an
    advertisement or a bit in a join word, and the advertisement's flags are
    set from the three known ones (and Delta's, the dedicated flag's value),
    plus the wire's own (always, opence_wire_host_reads_features)"""
    names = re.compile(r"\bHALO_PORT_(ADVERTISED_CAPABILITIES_FLAG|JOIN_UTF8|JOIN_ENEMY_ENTRY|JOIN_FEATURES|"
                       r"JOIN_MASK|JOIN_VERSION|CHAT_CAPABILITIES|VEHICLE_CAPABILITIES|ADVERTISED_PREVIEW_FLAG|JOIN_LOBBY)\b")
    limits = ROOT / "port/linux/include/halo_port_limits.h"
    users = sorted(str(path.relative_to(ROOT)) for path in code_files()
                   if path != limits and str(path.relative_to(ROOT)) not in COMPAT_WIRE
                   and names.search(path.read_text(encoding="latin-1")))
    assert not users, users
    handler = (ROOT / "source/networking/network_server_message_handler.c").read_text(encoding="latin-1")
    sets = re.findall(r"reserved\[HALO_PORT_ADVERTISED_FLAGS_OFFSET\]\s*\|?=\s*([^;]+);", handler)
    assert sets, "no advertisement flags found"
    for value in sets:
        # (the flag 0x08 only through the compatibility wire:
        # opence_wire_host_reads_features, always on)
        assert re.fullmatch(r"\s*(HALO_PORT_ADVERTISED_(DISTRIBUTED|IN_PROGRESS)_FLAG|delta_peer_advertised_flags\(\)|"
                            r"HALO_PORT_ADVERTISED_DISTRIBUTED_FLAG\s*\|\s*\(byte\)opence_wire_advertised_flags\("
                            r"opence_wire_host_reads_features\(\),\s*opence_wire_host_lobby_status\(\)\s*\|\|\s*"
                            r"opence_wire_host_answers_previews\(\)\))\s*", value), value
    peer = (ROOT / "port/linux/src/delta_peer_game.c").read_text(encoding="latin-1")
    body = re.search(r"unsigned char delta_peer_advertised_flags\(void\)\s*\{(.*?)\n\}", peer, re.S)
    assert body, "delta_peer_advertised_flags not found"
    returns = re.findall(r"return ([^;]+);", body.group(1))
    assert returns and all(value.strip() in ("0", "HALO_PORT_ADVERTISED_DEDICATED_FLAG") for value in returns), returns
