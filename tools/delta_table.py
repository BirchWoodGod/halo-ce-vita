#!/usr/bin/env python3
"""Makes, signs and checks Delta's legacy table (docs/delta/versioning.md, "The
signed table"; the game's side is port/linux/src/delta.c).

The table is a JSON document, legacy.json:

    {"delta_legacy": 1, "serial": 42, "issued": 1791331200,
     "wires": {"chupa-24a": {"announce": 24, "minimum": 11, "maximum": 24,
                             "follows": "build-154"}},
     "disabled_capabilities": [],
     "platform_policy": {"xbox": {"host_players": 16}}}

("platform_policy" is optional and reserved: per-platform limits Delta Peer
is to read, each bounded by the build's own hard limits). A row of a wire
from chupa-38a on may carry "layouts" (docs/delta/versioning.md, "Layouts"): facts
about OpenCE versions, by version, that its builds read by data:

    "chupa-38a": {"announce": 32, "minimum": 11, "maximum": 39,
                  "layouts": {"39": {"options_size": 48, "dropped_messages": [92]}}}

each fact's fields optional ("settings_size", "options_size",
"shield_effects_maximum", "dropped_messages", and from chupa-41a
"join_request_extra" with "join_request_fill": "zeros"; from chupa-43a
"join_request_version_at", "header_extra", "epoch_kind", "rider_ejection_up"
and "unit_state_parts": [{"bit": 7, "size": 28, "at": "after_up"}, ...]),
a fact holding until the next,
and used by a build only past its own DELTA_LEGACY_NEWEST and within
network_rules.h's limits (this tool refuses a fact past them).

A row may also carry "hosting" (docs/delta/versioning.md, "Auto-announce"): versions
the cross-play gate proved for hosting alone, oldest first, past its
announce; builds from auto-announce on announce the newest, older ones skip
it:

    "chupa-39a": {"announce": 39, "minimum": 11, "maximum": 40, "hosting": [41]}

A row of a wire from chupa-41a on may also carry "requires" (docs/delta/versioning.md,
"Host protections"): the host protections (delta.h's DELTA_HOST_PROTECTIONS)
a host must have to announce any number the row proves past its build's
own; a build without one announces its own number and still joins the row's
range. This tool refuses a name delta.h does not list, and a chupa-41a row
whose announce is past what its builds that skip "requires" announce (they
read announce alone: put the newer number in "hosting"):

    "chupa-41a": {"announce": 32, "minimum": 11, "maximum": 42, "hosting": [42],
                  "requires": ["hit_line_of_sight"]}

Beside "wires", a table may carry "platform_floors" (docs/delta/versioning.md,
"Platform floors"): by a platform's key (delta.h's DELTA_PLATFORM_NAMES), the
oldest network version a Delta machine of that platform may say in its HELLO
and still play with our hosts. Each platform's floor is its own; a platform
without one has none at run time (our consoles keep the build-time console
floor). Builds before 0.9.2 skip the section:

    "platform_floors": {"dreamcast": {"network": 42}}

This tool refuses a key delta.h does not list, the unknown platform, and on
--floor a number our clients don't join (HALO_PORT_NETWORK_VERSION_MINIMUM to
_MAXIMUM).

Its signature,
legacy.json.sig: the Ed25519 signature of legacy.json's exact bytes, as 128
hex digits and a line feed. A build reads only its own wire's row
(DELTA_WIRE in port/linux/include/delta.h), and takes it only if it widens
the numbers the build was made with. At most 16384 bytes (PUBLISH_SIZE): the
game reads up to 64 KB from the build with layout aliases on
(DELTA_LEGACY_DOCUMENT_SIZE), and builds before it 16 KB, so tables stay
under 16 KB until those builds are gone.

A layout may name another of its row's versions instead of a fact
("46": "44", an alias: that version's fact). Builds of wires from
chupa-45b on (ALIAS_WIRE) read it; older ones refuse the whole table, so this
tool writes and takes an alias only in such a wire's row, and make writes
one for each layout equal to an earlier one of its row.

    delta_table.py make --serial N [--from OLD.json] [--row WIRE=A,MIN,MAX[@build-N] ...] [--out legacy.json]
        this build's wire and numbers (delta.h, halo_port_limits.h) as a
        table; --from keeps another table's rows for the other wires;
        --row sets a wire's row (announce, minimum, maximum) as the
        cross-play gate proved it (tools/crossplay_test.py), with the
        OpenCE build it was proved against ("follows"), and may only
        widen that wire's row in --from and, for this build's wire, its
        built-in numbers; --take-back WIRE=A,MIN,MAX sets a wire's row back
        to its release's own numbers; a row keeps its layouts. This build's
        wire's row has this build's own facts (its versions past the one it
        announces); --layout WIRE=VERSION:FIELD=VALUE[,FIELD=VALUE...] adds
        a fact past the wire's own versions (dropped_messages: kinds joined
        by +; from chupa-43a also unit_part_after_up=BIT+SIZE and
        unit_part_last=BIT+SIZE), for a wire from chupa-38a on
        --hosting WIRE=VERSION[,VERSION...] adds versions the gate proved
        for hosting alone to a wire's row (its "hosting" list)
        --requires WIRE=NAME[,NAME...] adds host protections a host must have
        to announce past its own number (its "requires" list; only added to,
        and kept by every later make)
        --floor PLATFORM=VERSION sets a platform's floor (the oldest network
        version its Delta machines play our hosts at), PLATFORM=none takes
        it away; a make keeps the floors of --from
    delta_table.py sign --key KEY.pem legacy.json      writes legacy.json.sig
    delta_table.py verify [--public-key HEX [--last-epoch N]] legacy.json
        checks legacy.json.sig against the key (or delta_key.h's keys), and
        that the key may sign the serial's epoch
    delta_table.py next-serial [--from legacy.json] [--new-epoch]
        the next table's serial: one more, or the next epoch's first (a
        serial's top byte is its epoch: only the recovery key opens one)
    delta_table.py keygen --out KEY.pem
        a new key pair: the private key into KEY.pem (readable by you alone:
        keep it out of every repository; CI has it as a secret), the public
        half printed, as hex and as delta_key.h's C array

It uses the openssl command (OpenSSL 3, or the one $OPENSSL names) for
Ed25519, so nothing beyond Python's own library is needed.
"""

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DELTA = ROOT / "port" / "linux" / "include" / "delta.h"
RULES = ROOT / "port" / "linux" / "game" / "network_rules.h"
LIMITS = ROOT / "port" / "linux" / "include" / "halo_port_limits.h"
KEY_HEADER = ROOT / "port" / "linux" / "src" / "delta_key.h"

FORMAT = 1
# the largest table this tool publishes: the game's DELTA_LEGACY_DOCUMENT_SIZE
# of builds before 64 KB (it stays this until they are gone)
PUBLISH_SIZE = 16384
DOCUMENT_SIZE = PUBLISH_SIZE
MAXIMUM_VERSION = 65535
# platform_policy (reserved for Delta Peer's per-platform limits): platform
# and limit names, and each limit a small whole number
NAME = re.compile(r"[a-z0-9_]{1,32}")
# a row's "follows": the OpenCE build the cross-play gate proved it with
FOLLOWS = re.compile(r"[A-Za-z0-9._-]{1,31}")
# a row's "hosting": the versions proved for hosting alone (our host, their
# clients), oldest first, each once; delta.h's DELTA_HOSTING_MAXIMUM
HOSTING_MAXIMUM = 8
POLICY_MAXIMUM = 4096
# a row's "requires": host protections, each once, at most delta.h's
# DELTA_REQUIRES_MAXIMUM; the first wire whose builds read it, and for a
# wire some of whose released builds skip it, the newest number those
# announce (0.8.1d: chupa-41a, its own 32), which the row's announce may not
# pass while it requires anything
REQUIRES_WIRE = (41, "a")
REQUIRES_SKIPPED_ANNOUNCE = {"chupa-41a": 32}
# platform_floors: the most rows a game reads (delta.h's
# DELTA_PLATFORM_FLOORS_MAXIMUM), and a row's one field
FLOORS_MAXIMUM = 64
FLOOR_FIELDS = ("network",)
# the first wire whose builds read a row's layouts, and their join request's
# length in them
LAYOUT_WIRE = (38, "a")
# the first wire whose every build reads a layout alias ("46": "44")
ALIAS_WIRE = (45, "b")
JOIN_LAYOUT_WIRE = (41, "a")
WIRE_ID = re.compile(r"chupa-(\d{1,3})([a-z])")
LAYOUT_FIELDS = ("settings_size", "options_size", "shield_effects_maximum")
# (how deep the game's parser nests a document: delta.c's JSON_DEPTH, the
# document itself 1, another wire's row 3)
JSON_DEPTH = 8
# the game settings record and the gametype's options (network_rules.h): to
# 34, from 35; the record's bytes before the options
SETTINGS_SIZE, SETTINGS_EXTENDED_SIZE = 13120, 13136
OPTIONS_SIZE, OPTIONS_EXTENDED_SIZE = 0x1C, 0x2C
EXTENDED_OPTIONS_VERSION, SHIELD_EFFECTS_VERSION, SHIELD_EFFECTS_KIND = 35, 36, 91
# version 41's vote messages, which a build of it drops (network_rules.h)
VOTES_VERSION, VOTE_KINDS = 41, (78, 79, 94, 95)
# version 40's join request: the bytes after its first 0x70 (network_rules.h),
# and the one fill builds write
JOIN_REQUEST_VERSION, JOIN_REQUEST_EXTRA, JOIN_REQUEST_FILL = 40, 234, "zeros"
# versions 42 and 43, built in (network_rules.h): the record, the join
# request's length, the MCC-only kinds and 43's riding message, dropped
EPOCH_VERSION, DECK_VERSION, EPOCH_SETTINGS_SIZE, EPOCH_JOIN_REQUEST_EXTRA = 42, 43, 13200, 236
MCC_KINDS, RIDING_KIND = (97, 98, 99, 100, 103, 104, 105, 106), 107
# chupa-43a's facts (network_rules.h, "chupa-43a's facts"): the first wire
# whose builds read them, their one-number fields, and a unit state's further
# parts' places and the bits this build's own parts have
GENERIC_LAYOUT_WIRE = (43, "a")
GENERIC_FIELDS = ("join_request_version_at", "header_extra", "epoch_kind", "rider_ejection_up")
PART_PLACES = ("after_up", "last")
UNIT_PARTS_BUILT_IN = 0x3F
# (an Ed25519 public key's DER: this prefix, then its 32 bytes)
ED25519_SPKI_PREFIX = bytes.fromhex("302a300506032b6570032100")


class TableError(ValueError):
    pass


# ---------- the build's own numbers


def wire() -> str:
    match = re.search(r'^#define DELTA_WIRE "([^"]+)"', DELTA.read_text(encoding="utf-8"), re.M)
    if not match:
        raise SystemExit(f"no DELTA_WIRE in {DELTA}")
    return match.group(1)


def built_in() -> dict:
    """the numbers this build was made with (halo_port_limits.h)"""
    text = LIMITS.read_text(encoding="utf-8")

    def define(name):
        match = re.search(rf"^#define {name} (\d+)", text, re.M)
        if not match:
            raise SystemExit(f"{name} is not a number in {LIMITS}")
        return int(match.group(1))

    return {"announce": define("HALO_PORT_NETWORK_VERSION"),
            "minimum": define("HALO_PORT_NETWORK_VERSION_MINIMUM"),
            "maximum": define("HALO_PORT_NETWORK_VERSION_MAXIMUM")}


def header_number(path: Path, name: str) -> int:
    match = re.search(rf"^#define {name} (\d+)", path.read_text(encoding="utf-8"), re.M)
    if not match:
        raise SystemExit(f"{name} is not a number in {path}")
    return int(match.group(1))


def newest() -> int:
    """the newest OpenCE version whose rules this build has (DELTA_LEGACY_NEWEST)"""
    return header_number(DELTA, "DELTA_LEGACY_NEWEST")


def wire_newest() -> dict:
    """each wire's newest version every build of it plays by its own rules
    (DELTA_WIRE_LEGACY_NEWEST)"""
    text = DELTA.read_text(encoding="utf-8")
    block = text[text.index("#define DELTA_WIRE_LEGACY_NEWEST(X)"):]
    block = block[:block.index("\n\n")]
    return {name: int(number) for name, number in re.findall(r'X\("([^"]+)", (\d+)\)', block)}


def host_protections() -> dict:
    """the host protections a row may require, and whether this build has
    each (delta.h's DELTA_HOST_PROTECTIONS)"""
    text = DELTA.read_text(encoding="utf-8")
    block = text[text.index("#define DELTA_HOST_PROTECTIONS(X)"):]
    block = block[:block.index("\n/*")]
    return {name: has == "1" for name, has in re.findall(r"X\((\w+), ([01])\)", block)}


def platform_keys() -> dict:
    """the platforms' keys and numbers (delta.h's DELTA_PLATFORM_NAMES), the
    unknown platform's left out: it has no floor"""
    text = DELTA.read_text(encoding="utf-8")
    numbers = {name: int(value) for name, value in re.findall(r"\b_delta_platform_(\w+) = (\d+),", text)}
    block = text[text.index("#define DELTA_PLATFORM_NAMES(X)"):]
    block = block[:block.index("\n\n")]
    return {key: numbers[symbol] for symbol, key in re.findall(r'X\(_delta_platform_(\w+), "(\w+)"', block)
            if numbers[symbol]}


def check_floors(floors) -> None:
    """platform_floors, as the game reads it (delta.c's json_floors), and
    only platforms delta.h lists"""
    if not isinstance(floors, dict):
        raise TableError("platform_floors is not an object")
    if len(floors) > FLOORS_MAXIMUM:
        raise TableError(f"platform_floors has more than {FLOORS_MAXIMUM} rows (the game drops the table)")
    keys = platform_keys()
    for platform, row in floors.items():
        if platform not in keys:
            raise TableError(f"platform_floors' {platform!r} is not a platform delta.h lists (or is the unknown one)")
        if not isinstance(row, dict) or "network" not in row:
            raise TableError(f"platform_floors' {platform} has no network")
        for field in row:
            if field not in FLOOR_FIELDS:
                raise TableError(f"platform_floors' {platform} has a field named {field!r}")
        _integer(row["network"], 1, MAXIMUM_VERSION, f"platform_floors' {platform}.network")


def parse_floor(text: str) -> tuple:
    """--floor's PLATFORM=VERSION (or PLATFORM=none): the version within
    the numbers our clients join"""
    match = re.fullmatch(r"([a-z0-9_]{1,32})=(\d{1,5}|none)", text)
    if not match:
        raise TableError(f"--floor {text}: not PLATFORM=VERSION or PLATFORM=none")
    if match.group(1) not in platform_keys():
        raise TableError(f"--floor {text}: {match.group(1)} is not a platform delta.h lists (or is the unknown one)")
    if match.group(2) == "none":
        return match.group(1), None
    version = int(match.group(2))
    numbers = built_in()
    if not numbers["minimum"] <= version <= numbers["maximum"]:
        raise TableError(f"--floor {text}: not a version our clients join ({numbers['minimum']} to "
                         f"{numbers['maximum']})")
    return match.group(1), version


def reads_requires(name: str) -> bool:
    """whether a wire's builds read a row's requires (chupa-41a on)"""
    match = WIRE_ID.fullmatch(name)
    return bool(match) and (int(match.group(1)), match.group(2)) >= REQUIRES_WIRE


def limits() -> dict:
    """network_rules.h's limits on a table's facts, and delta.h's count"""
    growth = header_number(RULES, "NETWORK_RULES_LAYOUT_GROWTH_MAXIMUM")
    return {"settings": SETTINGS_EXTENDED_SIZE + growth, "shield": header_number(RULES, "NETWORK_RULES_SHIELD_EFFECTS_LIMIT"),
            "facts": header_number(DELTA, "DELTA_LAYOUT_FACTS"),
            "shield_built_in": header_number(RULES, "NETWORK_RULES_SHIELD_EFFECTS_MAXIMUM"),
            "join": header_number(RULES, "NETWORK_RULES_JOIN_REQUEST_EXTRA_LIMIT")}


def reads_join_layouts(name: str) -> bool:
    """whether a wire's builds read a layout's join request length (chupa-41a on)"""
    match = WIRE_ID.fullmatch(name)
    return bool(match) and (int(match.group(1)), match.group(2)) >= JOIN_LAYOUT_WIRE


def reads_generic_layouts(name: str) -> bool:
    """whether a wire's builds read chupa-43a's facts"""
    match = WIRE_ID.fullmatch(name)
    return bool(match) and (int(match.group(1)), match.group(2)) >= GENERIC_LAYOUT_WIRE


def generic_limits() -> dict:
    """network_rules.h's limits on chupa-43a's facts"""
    return {"header_extra": header_number(RULES, "NETWORK_RULES_HEADER_EXTRA_LIMIT"),
            "epoch_size": header_number(RULES, "NETWORK_RULES_EPOCH_SIZE"),
            "epoch_kind": header_number(RULES, "NETWORK_RULES_EPOCH_KIND_FIRST"),
            "part": header_number(RULES, "NETWORK_RULES_UNIT_PART_LIMIT"),
            "rider_ejection_up": header_number(RULES, "NETWORK_RULES_RIDER_EJECTION_LIMIT")}


def check_generic_fact(where: str, fact: dict) -> None:
    """a fact's chupa-43a fields, as network_rules_layout_apply takes them
    (each within its limits, or a build would refuse it)"""
    bounds = generic_limits()
    for field in GENERIC_FIELDS:
        if field in fact:
            _integer(fact[field], 0, MAXIMUM_VERSION, f"{where}'s {field}")
    if fact.get("header_extra", 0) > bounds["header_extra"]:
        raise TableError(f"{where}'s header_extra is at most {bounds['header_extra']}")
    if fact.get("epoch_kind"):
        if not bounds["epoch_kind"] <= fact["epoch_kind"] <= 255:
            raise TableError(f"{where}'s epoch_kind is a kind from {bounds['epoch_kind']} to 255")
        if fact.get("header_extra", 0) < bounds["epoch_size"]:
            raise TableError(f"{where}'s epoch_kind needs header_extra of {bounds['epoch_size']} or more in the fact")
    if fact.get("rider_ejection_up", 0) > bounds["rider_ejection_up"]:
        raise TableError(f"{where}'s rider_ejection_up is at most {bounds['rider_ejection_up']}")
    if "join_request_version_at" in fact and \
            fact["join_request_version_at"] + 2 > fact.get("join_request_extra", JOIN_REQUEST_EXTRA):
        raise TableError(f"{where}'s join_request_version_at is past the join request's bytes")
    parts = fact.get("unit_state_parts", [])
    if not isinstance(parts, list) or len(parts) > 8:
        raise TableError(f"{where}'s unit_state_parts is not a list of at most 8 parts")
    bits = set()
    for part in parts:
        if not isinstance(part, dict) or set(part) != {"bit", "size", "at"}:
            raise TableError(f"{where}'s unit state part is not {{bit, size, at}}")
        _integer(part["bit"], 0, 7, f"{where}'s unit state part's bit")
        _integer(part["size"], 1, bounds["part"], f"{where}'s unit state part's size")
        if part["at"] not in PART_PLACES:
            raise TableError(f"{where}'s unit state part is at one of {', '.join(PART_PLACES)}")
        if UNIT_PARTS_BUILT_IN & (1 << part["bit"]) or part["bit"] in bits:
            raise TableError(f"{where}'s unit state part {part['bit']} is built in or named twice")
        bits.add(part["bit"])


def reads_aliases(name: str) -> bool:
    """whether a wire's builds read layout aliases (ALIAS_WIRE on)"""
    match = WIRE_ID.fullmatch(name)
    return bool(match) and (int(match.group(1)), match.group(2)) >= ALIAS_WIRE


def resolve_aliases(name: str, layouts: dict) -> dict:
    """a row's layouts with each alias its version's copy of the fact it
    names, which must be one of the row's own facts (delta.c's json_layouts)"""
    resolved = {}
    for version, fact in layouts.items():
        if isinstance(fact, str):
            if not re.fullmatch(r"[1-9]\d{0,4}", fact) or fact == version:
                raise TableError(f"wire {name}'s layout {version} names {fact!r}, not another version")
            target = layouts.get(fact)
            if not isinstance(target, dict):
                raise TableError(f"wire {name}'s layout {version} names {fact}, which is no fact of the row")
            fact = target
        resolved[version] = fact
    return resolved


def alias_layouts(layouts: dict) -> dict:
    """a row's layouts with each fact equal to an earlier one's written as
    an alias of the earliest such"""
    out = {}
    for version, fact in sorted(layouts.items(), key=lambda item: int(item[0])):
        earlier = next((other for other, value in out.items() if isinstance(value, dict) and value == fact), None)
        out[version] = earlier if earlier is not None and isinstance(fact, dict) else fact
    return out


def reads_layouts(name: str) -> bool:
    """whether a wire's builds read layouts (chupa-38a on)"""
    match = WIRE_ID.fullmatch(name)
    return bool(match) and (int(match.group(1)), match.group(2)) >= LAYOUT_WIRE


# ---------- layouts (as network_rules.c reads them)


def built_in_layout(version: int, own_newest: int = None) -> dict:
    """a version's built-in layout (network_rules_layout_built_in)"""
    rules = min(version, newest() if own_newest is None else own_newest)
    return {"settings_size": EPOCH_SETTINGS_SIZE if rules >= EPOCH_VERSION else
            SETTINGS_EXTENDED_SIZE if rules >= EXTENDED_OPTIONS_VERSION else SETTINGS_SIZE,
            "options_size": OPTIONS_EXTENDED_SIZE if rules >= EXTENDED_OPTIONS_VERSION else OPTIONS_SIZE,
            "shield_effects_maximum": limits()["shield_built_in"],
            "dropped_messages": sorted(([SHIELD_EFFECTS_KIND] if rules >= SHIELD_EFFECTS_VERSION else []) +
                                       (list(VOTE_KINDS) if rules >= VOTES_VERSION else []) +
                                       (list(MCC_KINDS) if rules >= EPOCH_VERSION else []) +
                                       ([RIDING_KIND] if rules >= DECK_VERSION else [])),
            "join_request_extra": EPOCH_JOIN_REQUEST_EXTRA if rules >= EPOCH_VERSION else
            JOIN_REQUEST_EXTRA if rules >= JOIN_REQUEST_VERSION else 0}


def apply_layouts(version: int, facts: dict, own_newest: int) -> tuple:
    """a version's layout with a row's facts (network_rules_layout_apply):
    the layout, and the fields past the limits, not taken"""
    layout = built_in_layout(version, own_newest)
    bounds = limits()
    refused = []
    for fact_version in sorted(int(number) for number in facts):
        if fact_version <= own_newest or fact_version > version:
            continue
        fact = facts[str(fact_version)]
        if fact.get("options_size"):
            settings = layout["settings_size"] + fact["options_size"] - layout["options_size"]
            if fact["options_size"] >= layout["options_size"] and settings <= bounds["settings"]:
                layout["options_size"], layout["settings_size"] = fact["options_size"], settings
            else:
                refused.append(f"{fact_version}: options_size {fact['options_size']}")
        if fact.get("settings_size"):
            if layout["settings_size"] <= fact["settings_size"] <= bounds["settings"]:
                layout["settings_size"] = fact["settings_size"]
            else:
                refused.append(f"{fact_version}: settings_size {fact['settings_size']}")
        if fact.get("shield_effects_maximum"):
            if layout["shield_effects_maximum"] <= fact["shield_effects_maximum"] <= bounds["shield"]:
                layout["shield_effects_maximum"] = fact["shield_effects_maximum"]
            else:
                refused.append(f"{fact_version}: shield_effects_maximum {fact['shield_effects_maximum']}")
        if "join_request_extra" in fact:
            if fact.get("join_request_fill", JOIN_REQUEST_FILL) == JOIN_REQUEST_FILL and \
                    fact["join_request_extra"] <= bounds["join"]:
                layout["join_request_extra"] = fact["join_request_extra"]
            else:
                refused.append(f"{fact_version}: join_request_extra {fact['join_request_extra']}")
        layout["dropped_messages"] = sorted(set(layout["dropped_messages"]) | set(fact.get("dropped_messages", [])))
    return layout, refused


def built_in_facts() -> dict:
    """this build's own facts, for its wire's row: each version past the one
    it announces to the newest whose rules it has (informational: its builds
    go by their own rules for them)"""
    facts = {}
    for version in range(built_in()["announce"] + 1, newest() + 1):
        layout = built_in_layout(version)
        fact = {"settings_size": layout["settings_size"], "options_size": layout["options_size"]}
        if version >= SHIELD_EFFECTS_VERSION:
            fact["shield_effects_maximum"] = layout["shield_effects_maximum"]
            fact["dropped_messages"] = layout["dropped_messages"]
        if version >= JOIN_REQUEST_VERSION:
            fact["join_request_extra"] = layout["join_request_extra"]
            fact["join_request_fill"] = JOIN_REQUEST_FILL
        if version >= EPOCH_VERSION:
            fact.update({"join_request_version_at": 234, "header_extra": 4, "epoch_kind": 96,
                         "unit_state_parts": [{"bit": 6, "size": 30, "at": "last"}]})
        if version >= DECK_VERSION:
            fact["unit_state_parts"].append({"bit": 7, "size": 28, "at": "after_up"})
            fact["rider_ejection_up"] = 200
        facts[str(version)] = fact
    return facts


def parse_layout(text: str) -> tuple:
    """--layout's WIRE=VERSION:FIELD=VALUE[,FIELD=VALUE...]"""
    match = re.fullmatch(r"([a-z0-9-]{1,31})=(\d{1,5}):([a-z_]+=[0-9+]+(?:,[a-z_]+=[0-9+]+)*)", text)
    if not match:
        raise TableError(f"--layout {text}: not WIRE=VERSION:FIELD=VALUE[,FIELD=VALUE...]")
    version = int(match.group(2))
    if not 1 <= version <= MAXIMUM_VERSION - 1:
        raise TableError(f"--layout {text}: not a version")
    fact = {}
    for pair in match.group(3).split(","):
        field, value = pair.split("=")
        if field in fact:
            raise TableError(f"--layout {text}: {field} twice")
        if field == "dropped_messages":
            kinds = [int(kind) for kind in value.split("+") if kind]
            if not kinds or not all(1 <= kind <= 255 for kind in kinds):
                raise TableError(f"--layout {text}: dropped_messages are kinds 1 to 255")
            fact[field] = sorted(set(kinds))
        elif field in LAYOUT_FIELDS and "+" not in value:
            fact[field] = int(value)
        elif field in GENERIC_FIELDS and "+" not in value:
            fact[field] = int(value)
        elif field in ("unit_part_after_up", "unit_part_last") and re.fullmatch(r"\d+\+\d+", value):
            bit, size = (int(number) for number in value.split("+"))
            fact.setdefault("unit_state_parts", []).append({"bit": bit, "size": size, "at": field[len("unit_part_"):]})
        elif field == "join_request_extra" and "+" not in value:
            if int(value) > limits()["join"]:
                raise TableError(f"--layout {text}: join_request_extra is at most {limits()['join']}")
            fact[field] = int(value)
            fact["join_request_fill"] = JOIN_REQUEST_FILL
        else:
            raise TableError(f"--layout {text}: no field {field}={value}")
    if any(field in fact for field in GENERIC_FIELDS + ("unit_state_parts",)):
        if not reads_generic_layouts(match.group(1)):
            raise TableError(f"--layout {text}: {match.group(1)}'s builds read none of chupa-43a's facts")
        try:
            check_generic_fact(f"--layout {text}", fact)
        except TableError as error:
            raise TableError(str(error)) from None
    return match.group(1), str(version), fact


# ---------- the document


def _no_duplicates(pairs):
    keys = [key for key, _ in pairs]
    if len(keys) != len(set(keys)):
        raise TableError("a key appears twice")
    return dict(pairs)


def _integer(value, minimum, maximum, name):
    if type(value) is not int or not minimum <= value <= maximum:
        raise TableError(f"{name} is not a whole number from {minimum} to {maximum}")
    return value


def parse(document: bytes, own_wire: str = None) -> dict:
    """the table, checked as the game checks it (delta.c), or TableError"""
    if len(document) > DOCUMENT_SIZE:
        raise TableError(f"it is {len(document)} bytes, more than {DOCUMENT_SIZE}")
    try:
        table = json.loads(document.decode("utf-8"), object_pairs_hook=_no_duplicates,
                           parse_constant=lambda name: (_ for _ in ()).throw(TableError(name)))
    except (UnicodeDecodeError, json.JSONDecodeError) as error:
        raise TableError(f"it is not JSON: {error}") from None
    if not isinstance(table, dict):
        raise TableError("it is not an object")
    for key in ("delta_legacy", "serial", "wires"):
        if key not in table:
            raise TableError(f"it has no {key}")
    if _integer(table["delta_legacy"], 0, 1000000, "delta_legacy") != FORMAT:
        raise TableError(f"its format is {table['delta_legacy']}, not {FORMAT}")
    _integer(table["serial"], 1, 2 ** 32 - 2, "serial")
    if "issued" in table:
        _integer(table["issued"], 0, 2 ** 53, "issued")
    if not isinstance(table["wires"], dict):
        raise TableError("wires is not an object")
    for name, row in table["wires"].items():
        if not isinstance(row, dict) or not all(key in row for key in ("announce", "minimum", "maximum")):
            raise TableError(f"wire {name}'s row has no announce, minimum and maximum")
        for key in ("announce", "minimum", "maximum"):
            _integer(row[key], 1, MAXIMUM_VERSION, f"wire {name}'s {key}")
        if not row["minimum"] <= row["announce"] <= row["maximum"]:
            raise TableError(f"wire {name}'s row is not a range")
        if "follows" in row and not (isinstance(row["follows"], str) and FOLLOWS.fullmatch(row["follows"])):
            raise TableError(f"wire {name}'s follows is not an OpenCE build's tag")
        if "hosting" in row:
            check_hosting(name, row["hosting"])
        if "requires" in row:
            check_requires(name, row)
        if "layouts" in row:
            check_layouts(name, row["layouts"])
    policy = table.get("platform_policy", {})
    if not isinstance(policy, dict):
        raise TableError("platform_policy is not an object")
    for platform, limits in policy.items():
        if not NAME.fullmatch(platform) or not isinstance(limits, dict):
            raise TableError(f"platform_policy's {platform!r} is not a platform's limits")
        for name, value in limits.items():
            if not NAME.fullmatch(name):
                raise TableError(f"platform_policy's {platform} has a limit named {name!r}")
            _integer(value, 0, POLICY_MAXIMUM, f"platform_policy's {platform}.{name}")
    if "platform_floors" in table:
        check_floors(table["platform_floors"])
    if depth(table) > JSON_DEPTH:
        raise TableError(f"it nests deeper than {JSON_DEPTH} (the game's parser drops it)")
    disabled = table.get("disabled_capabilities", [])
    if not isinstance(disabled, list) or len(disabled) > 64 or not all(isinstance(name, str) for name in disabled):
        raise TableError("disabled_capabilities is not a list of names")
    if own_wire is not None:
        check_widens(table, own_wire, built_in())
    return table


def depth(value, level=1) -> int:
    """how deep a value nests, the document 1 (as delta.c counts; another
    wire's row is 3)"""
    if isinstance(value, dict):
        return max([level] + [depth(item, level + 1) for item in value.values()])
    if isinstance(value, list):
        return max([level] + [depth(item, level + 1) for item in value])
    return level - 1


def check_layouts(name: str, layouts) -> None:
    """a row's layouts, as the game reads them (delta.c's json_layouts)"""
    if not isinstance(layouts, dict):
        raise TableError(f"wire {name}'s layouts is not an object")
    if len(layouts) > limits()["facts"]:
        raise TableError(f"wire {name} has more than {limits()['facts']} layout facts")
    if any(isinstance(fact, str) for fact in layouts.values()) and not reads_aliases(name):
        raise TableError(f"wire {name}'s layouts have an alias, which its builds refuse (wires from chupa-"
                         f"{ALIAS_WIRE[0]}{ALIAS_WIRE[1]} on read them)")
    resolve_aliases(name, layouts)
    for version, fact in layouts.items():
        if isinstance(fact, str):
            continue
        if not re.fullmatch(r"[1-9]\d{0,4}", version) or int(version) > MAXIMUM_VERSION:
            raise TableError(f"wire {name}'s layout {version!r} is not a version")
        if not isinstance(fact, dict):
            raise TableError(f"wire {name}'s layout {version} is not an object or a version's name")
        for field in LAYOUT_FIELDS:
            if field in fact:
                _integer(fact[field], 0, MAXIMUM_VERSION, f"wire {name}'s layout {version}'s {field}")
        if "join_request_extra" in fact:
            _integer(fact["join_request_extra"], 0, MAXIMUM_VERSION, f"wire {name}'s layout {version}'s join_request_extra")
        if "join_request_fill" in fact and not isinstance(fact["join_request_fill"], str):
            raise TableError(f"wire {name}'s layout {version}'s join_request_fill is not a name")
        if any(field in fact for field in GENERIC_FIELDS + ("unit_state_parts",)):
            check_generic_fact(f"wire {name}'s layout {version}", fact)
        kinds = fact.get("dropped_messages", [])
        if not isinstance(kinds, list) or len(kinds) > 255:
            raise TableError(f"wire {name}'s layout {version}'s dropped_messages is not a list of kinds")
        for kind in kinds:
            _integer(kind, 1, 255, f"wire {name}'s layout {version}'s dropped message")


def check_hosting(name: str, hosting) -> None:
    """a row's hosting list, as the game reads it (delta.c's json_hosting)"""
    if not isinstance(hosting, list) or len(hosting) > HOSTING_MAXIMUM:
        raise TableError(f"wire {name}'s hosting is not a list of at most {HOSTING_MAXIMUM} versions")
    for version in hosting:
        _integer(version, 1, MAXIMUM_VERSION, f"wire {name}'s hosting version")
    if any(later <= earlier for earlier, later in zip(hosting, hosting[1:])):
        raise TableError(f"wire {name}'s hosting is not oldest first, each once")


def check_requires(name: str, row: dict) -> None:
    """a row's requires, as the game reads it (delta.c's json_requires), its
    names the ones delta.h lists"""
    requires = row["requires"]
    maximum = header_number(DELTA, "DELTA_REQUIRES_MAXIMUM")
    if not isinstance(requires, list) or len(requires) > maximum or not all(isinstance(item, str) for item in requires):
        raise TableError(f"wire {name}'s requires is not a list of at most {maximum} names")
    if len(set(requires)) != len(requires):
        raise TableError(f"wire {name}'s requires names a protection twice")
    known = host_protections()
    for protection in requires:
        if protection not in known:
            raise TableError(f"wire {name} requires an unknown host protection {protection!r} (delta.h's "
                             f"DELTA_HOST_PROTECTIONS: {', '.join(known)})")
    if requires and not reads_requires(name):
        raise TableError(f"wire {name}'s builds read no requires (wires from chupa-{REQUIRES_WIRE[0]}"
                         f"{REQUIRES_WIRE[1]} on do)")
    ceiling = REQUIRES_SKIPPED_ANNOUNCE.get(name)
    if requires and ceiling is not None and row["announce"] > ceiling:
        raise TableError(f"wire {name}'s announce {row['announce']} is past {ceiling}, which its builds that skip "
                         f"requires announce: they would host it unchecked (put it in hosting)")


def missing_protections(row: dict) -> list:
    """the protections a row requires that this build lacks"""
    known = host_protections()
    return [protection for protection in row.get("requires", []) if not known.get(protection)]


def add_requires(row: dict, names) -> dict:
    """a row with protections added to its requires (each once, in order)"""
    requires = list(row.get("requires", []))
    requires += [name for name in names if name not in requires]
    return dict(row, requires=requires) if requires else row


def parse_requires(text: str) -> tuple:
    """--requires's WIRE=NAME[,NAME...]"""
    match = re.fullmatch(r"([a-z0-9-]{1,31})=([a-z0-9_]{1,31}(?:,[a-z0-9_]{1,31})*)", text)
    if not match:
        raise TableError(f"--requires {text}: not WIRE=NAME[,NAME...]")
    return match.group(1), match.group(2).split(",")


def hosting_newest(row: dict) -> int:
    """the newest version a row proves for hosting (its announce, or its
    hosting list's newest): what builds that read the list announce"""
    return max([row["announce"], *row.get("hosting", [])])


def add_hosting(row: dict, versions) -> dict:
    """a row with versions proved for hosting added (past its announce only;
    the newest HOSTING_MAXIMUM kept)"""
    hosting = sorted(set(row.get("hosting", [])) | {version for version in versions if version > row["announce"]})
    hosting = [version for version in hosting if version > row["announce"]][-HOSTING_MAXIMUM:]
    row = {key: value for key, value in row.items() if key != "hosting"}
    if hosting:
        row["hosting"] = hosting
    return row


def parse_hosting(text: str) -> tuple:
    """--hosting's WIRE=VERSION[,VERSION...]"""
    match = re.fullmatch(r"([a-z0-9-]{1,31})=(\d{1,5}(?:,\d{1,5})*)", text)
    if not match:
        raise TableError(f"--hosting {text}: not WIRE=VERSION[,VERSION...]")
    versions = [int(version) for version in match.group(2).split(",")]
    if not all(1 <= version <= MAXIMUM_VERSION for version in versions):
        raise TableError(f"--hosting {text}: not a version")
    return match.group(1), versions


def check_widens(table: dict, own_wire: str, floor: dict) -> None:
    """a row may only widen the built-in numbers (as the game takes it)"""
    row = table["wires"].get(own_wire)
    if row is None:
        return
    if row["announce"] < floor["announce"] or row["minimum"] > floor["minimum"] or \
            row["maximum"] < floor["maximum"]:
        raise TableError(f"wire {own_wire}'s row {row} narrows the built-in {floor}")


def parse_row(text: str) -> tuple:
    """--row's WIRE=ANNOUNCE,MINIMUM,MAXIMUM[@OPENCE_BUILD]"""
    match = re.fullmatch(r"([a-z0-9-]{1,31})=(\d{1,5}),(\d{1,5}),(\d{1,5})(?:@([A-Za-z0-9._-]{1,31}))?", text)
    if not match:
        raise TableError(f"--row {text}: not WIRE=ANNOUNCE,MINIMUM,MAXIMUM[@OPENCE_BUILD]")
    announce, minimum, maximum = (int(match.group(index)) for index in (2, 3, 4))
    if not (1 <= minimum <= announce <= maximum <= MAXIMUM_VERSION):
        raise TableError(f"--row {text}: needs 1 <= minimum <= announce <= maximum <= {MAXIMUM_VERSION}")
    row = {"announce": announce, "minimum": minimum, "maximum": maximum}
    if match.group(5):
        row["follows"] = match.group(5)
    return match.group(1), row


def widens(row: dict, floor: dict) -> bool:
    return row["announce"] >= floor["announce"] and row["minimum"] <= floor["minimum"] and \
        row["maximum"] >= floor["maximum"]


def numbers(row: dict) -> dict:
    return {key: row[key] for key in ("announce", "minimum", "maximum", "follows", "hosting", "requires") if key in row}


def make(serial: int, issued: int = None, previous: dict = None, rows: dict = None, take_back: dict = None,
         layouts: list = None, hosting: list = None, requires: list = None, floors: list = None) -> bytes:
    wires = {name: dict(row) for name, row in previous["wires"].items()} if previous else {}
    # (aliases read as their facts while the rows are made; written again
    # below for the wires that read them)
    for name, row in wires.items():
        if "layouts" in row:
            row["layouts"] = resolve_aliases(name, row["layouts"])
    old = wires.get(wire())
    wires[wire()] = built_in()
    if old and widens(old, wires[wire()]):
        wires[wire()] = numbers(old)
    elif old and "requires" in old:
        # (a protection required is never dropped by a make: only a person
        # editing the table takes one away)
        wires[wire()] = add_requires(wires[wire()], old["requires"])
    # (this build's wire: its own facts, and the facts past them a table has)
    if reads_layouts(wire()):
        facts = {version: fact for version, fact in ((old or {}).get("layouts") or {}).items()
                 if int(version) > newest()}
        wires[wire()]["layouts"] = dict(built_in_facts(), **facts)
    elif old and "layouts" in old:
        wires[wire()]["layouts"] = old["layouts"]
    for name, row in (rows or {}).items():
        floor = wires.get(name)
        if floor and not widens(row, floor):
            raise TableError(f"--row {name}: {row} narrows {floor} (a table only widens)")
        if floor and "layouts" in floor:
            row = dict(row, layouts=floor["layouts"])
        if floor and "hosting" in floor:
            row = add_hosting(row, floor["hosting"])
        if floor and "requires" in floor:
            row = add_requires(row, floor["requires"])
        wires[name] = row
    # (a follow taken back: the row set to the wire's shipped numbers again,
    # which builds of that wire take, being no less than what they shipped
    # with; this build's own wire never below its built-in numbers)
    for name, row in (take_back or {}).items():
        if name == wire() and not widens(row, built_in()):
            raise TableError(f"--take-back {name}: {row} is below this build's own numbers {built_in()}")
        if name in wires and "layouts" in wires[name]:
            row = dict(row, layouts=wires[name]["layouts"])
        if name in wires and "requires" in wires[name]:
            row = add_requires(row, wires[name]["requires"])
        wires[name] = row
    # (versions proved for hosting alone: builds that read the list announce
    # the newest, older ones the row's announce, so the row is otherwise kept)
    for name, versions in hosting or []:
        if name not in wires:
            raise TableError(f"--hosting {name}: the table has no row for it")
        if not all(version >= wires[name]["minimum"] for version in versions):
            raise TableError(f"--hosting {name}: a version below the row's minimum {wires[name]['minimum']}")
        layouts_kept = wires[name].get("layouts")
        wires[name] = add_hosting(wires[name], versions)
        if layouts_kept is not None:
            wires[name]["layouts"] = layouts_kept
    # (host protections a row requires: only ever added to)
    for name, names in requires or []:
        if name not in wires:
            raise TableError(f"--requires {name}: the table has no row for it")
        wires[name] = add_requires(wires[name], names)
    # (a fact past a wire's own versions: what its builds read by data)
    for name, version, fact in layouts or []:
        if not reads_layouts(name):
            raise TableError(f"--layout {name}: its builds read no layouts (wires from chupa-{LAYOUT_WIRE[0]}"
                             f"{LAYOUT_WIRE[1]} on do)")
        if name not in wires:
            raise TableError(f"--layout {name}: the table has no row for it")
        own = wire_newest().get(name)
        if own is None:
            raise TableError(f"--layout {name}: not a wire of DELTA_WIRE_LEGACY_NEWEST")
        if int(version) <= own:
            raise TableError(f"--layout {name}={version}: {name}'s builds have {version}'s rules (to {own})")
        if "join_request_extra" in fact and not reads_join_layouts(name):
            raise TableError(f"--layout {name}: its builds read no join request length (wires from chupa-"
                             f"{JOIN_LAYOUT_WIRE[0]}{JOIN_LAYOUT_WIRE[1]} on do)")
        facts = dict(wires[name].get("layouts") or {})
        facts[version] = dict(facts.get(version, {}), **fact)
        _, refused = apply_layouts(int(version), facts, own)
        if refused:
            raise TableError(f"--layout {name}={version}: past what its builds take: {', '.join(refused)}")
        wires[name]["layouts"] = dict(sorted(facts.items(), key=lambda item: int(item[0])))
    for name, row in wires.items():
        if "layouts" in row and reads_aliases(name):
            row["layouts"] = alias_layouts(row["layouts"])
    table = {
        "delta_legacy": FORMAT,
        "serial": serial,
        "issued": int(time.time()) if issued is None else issued,
        "wires": dict(sorted(wires.items())),
        "disabled_capabilities": list(previous.get("disabled_capabilities", [])) if previous else [],
    }
    if previous and "platform_policy" in previous:
        table["platform_policy"] = previous["platform_policy"]
    # (the platforms' floors: kept from --from, set or taken away by --floor)
    kept = {platform: dict(row) for platform, row in ((previous or {}).get("platform_floors") or {}).items()}
    for platform, version in floors or []:
        if version is None:
            kept.pop(platform, None)
        else:
            kept[platform] = {"network": version}
    if kept:
        keys = platform_keys()
        table["platform_floors"] = dict(sorted(kept.items(), key=lambda item: keys[item[0]]))
    # compact: a table with every layout fact must fit DOCUMENT_SIZE (the
    # game's DELTA_LEGACY_DOCUMENT_SIZE); readers skip whitespace anyway
    document = (json.dumps(table, separators=(",", ":")) + "\n").encode()
    parse(document, wire())
    return document


# ---------- Ed25519, with openssl


def openssl() -> str:
    """an openssl command that does Ed25519 (OpenSSL 3; macOS's LibreSSL does not)"""
    candidates = [os.environ["OPENSSL"]] if os.environ.get("OPENSSL") else \
        ["openssl", "/opt/homebrew/opt/openssl@3/bin/openssl", "/usr/local/opt/openssl@3/bin/openssl"]
    for candidate in candidates:
        path = shutil.which(candidate)
        if not path:
            continue
        version = subprocess.run([path, "version"], capture_output=True, text=True).stdout
        if version.startswith("OpenSSL 3"):
            return path
    raise SystemExit("needs OpenSSL 3's openssl command (or $OPENSSL naming one)")


def run(arguments, **kwargs) -> bytes:
    return subprocess.run([openssl(), *arguments], check=True, capture_output=True, **kwargs).stdout


def public_key(key: Path) -> bytes:
    der = run(["pkey", "-in", str(key), "-pubout", "-outform", "DER"])
    if not der.startswith(ED25519_SPKI_PREFIX) or len(der) != len(ED25519_SPKI_PREFIX) + 32:
        raise SystemExit(f"{key} is not an Ed25519 key")
    return der[len(ED25519_SPKI_PREFIX):]


def keygen(out: Path) -> bytes:
    if out.exists():
        raise SystemExit(f"{out} exists: not replaced")
    descriptor = os.open(str(out), os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    os.close(descriptor)
    run(["genpkey", "-algorithm", "ed25519", "-out", str(out)])
    os.chmod(out, 0o600)
    return public_key(out)


def c_array(key: bytes) -> str:
    return "\n".join("\t\t" + " ".join(f"0x{byte:02x}," for byte in half) for half in (key[:16], key[16:]))


def sign_bytes(key: Path, document: bytes) -> bytes:
    with tempfile.TemporaryDirectory() as directory:
        text = Path(directory) / "document"
        signature = Path(directory) / "signature"
        text.write_bytes(document)
        run(["pkeyutl", "-sign", "-inkey", str(key), "-rawin", "-in", str(text), "-out", str(signature)])
        raw = signature.read_bytes()
    if len(raw) != 64:
        raise SystemExit(f"openssl gave a {len(raw)}-byte signature")
    return raw


def verify_bytes(key: bytes, document: bytes, signature: bytes) -> bool:
    with tempfile.TemporaryDirectory() as directory:
        text = Path(directory) / "document"
        signature_file = Path(directory) / "signature"
        public = Path(directory) / "public.der"
        text.write_bytes(document)
        signature_file.write_bytes(signature)
        public.write_bytes(ED25519_SPKI_PREFIX + key)
        result = subprocess.run([openssl(), "pkeyutl", "-verify", "-pubin", "-keyform", "DER", "-inkey",
                                 str(public), "-rawin", "-in", str(text), "-sigfile", str(signature_file)],
                                capture_output=True)
    return result.returncode == 0


def signature_from_text(text: str) -> bytes:
    text = text.rstrip(" \t\r\n")
    if not re.fullmatch(r"[0-9a-fA-F]{128}", text):
        raise TableError("the signature is not 128 hex digits")
    return bytes.fromhex(text)


def header_keys():
    """delta_key.h's keys (the block before the test key's #else), but zeros"""
    text = KEY_HEADER.read_text().split("#else", 1)[0]
    keys = []
    for block in re.findall(r"\{([^{}]*)\}", text):
        values = re.findall(r"0x([0-9a-fA-F]{2})", block)
        if len(values) == 32:
            key = bytes(int(value, 16) for value in values)
            if any(key):
                keys.append(key)
    return keys


def epoch(serial: int) -> int:
    """a serial's epoch: its top byte (delta_key.h)"""
    return serial >> 24


def next_serial(previous: int, new_epoch: bool = False) -> int:
    """the serial after previous: one more, or with new_epoch the first of
    the next epoch, which only the recovery key may sign"""
    if not new_epoch:
        if epoch(previous + 1) != epoch(previous):
            raise TableError(f"serial {previous} is its epoch's last: a new epoch needs the recovery key")
        return previous + 1
    if epoch(previous) >= 255:
        raise TableError("no epoch after 255")
    return ((epoch(previous) + 1) << 24) | 1


def header_last_epochs():
    """delta_key.h's last epoch of each key, in its keys' order"""
    text = KEY_HEADER.read_text().split("#else", 1)[0]
    match = re.search(r"delta_key_last_epochs\[\]\s*=\s*\{([^}]*)\}", text)
    return [int(value) for value in re.findall(r"\d+", match.group(1))] if match else []


def check(document: bytes, signature_text: str, keys, last_epochs=None) -> dict:
    """the signed table, checked as the game does: size, signature, the
    signing key's last epoch (each key's in last_epochs, by default every
    one), then the document (but not against a build's numbers); TableError
    if not"""
    if len(document) > DOCUMENT_SIZE:
        raise TableError(f"it is {len(document)} bytes, more than {DOCUMENT_SIZE}")
    signature = signature_from_text(signature_text)
    signer = next((index for index, key in enumerate(keys) if verify_bytes(key, document, signature)), None)
    if signer is None:
        raise TableError("its signature does not match")
    table = parse(document)
    last = (last_epochs or [255] * len(keys))[signer]
    if epoch(table["serial"]) > last:
        raise TableError(f"its epoch ({epoch(table['serial'])}) is past its key's last ({last})")
    return table


def signed_table(document: bytes, signature: bytes) -> bytes:
    """the table as the game caches it and passes it on: the signature's hex
    digits, a line feed, the document"""
    return signature.hex().encode() + b"\n" + document


# ---------- the commands


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    command = commands.add_parser("make")
    command.add_argument("--serial", type=int, required=True)
    command.add_argument("--issued", type=int)
    command.add_argument("--from", dest="previous", type=Path, help="a table whose other wires' rows to keep")
    command.add_argument("--row", action="append", default=[],
                         help="WIRE=ANNOUNCE,MINIMUM,MAXIMUM[@OPENCE_BUILD], a wire's row (and the OpenCE build it follows)")
    command.add_argument("--take-back", action="append", default=[], metavar="WIRE=A,MIN,MAX",
                         help="a wire's row set back to its release's own numbers (a follow taken back); exactly "
                              "the shipped numbers: a row below them makes every build of the wire drop the table")
    command.add_argument("--layout", action="append", default=[], metavar="WIRE=VERSION:FIELD=VALUE,...",
                         help="a layout fact for a wire's row (chupa-38a on): settings_size, options_size, "
                              "shield_effects_maximum, dropped_messages (kinds joined by +), join_request_extra "
                              "(chupa-41a on: the join request's zero bytes past 0x70), past the wire's own "
                              "versions and within what its builds take")
    command.add_argument("--hosting", action="append", default=[], metavar="WIRE=VERSION[,VERSION...]",
                         help="versions the cross-play gate proved for hosting alone (our host, their clients) "
                              "for a wire's row: its builds from auto-announce on announce the newest; older "
                              "builds skip the list")
    command.add_argument("--requires", action="append", default=[], metavar="WIRE=NAME[,NAME...]",
                         help="host protections (delta.h's DELTA_HOST_PROTECTIONS) a host must have to announce "
                              "past its own number, added to a wire's row (chupa-41a on); a build without one "
                              "announces its own number")
    command.add_argument("--floor", action="append", default=[], metavar="PLATFORM=VERSION",
                         help="a platform's floor: the oldest network version its Delta machines play our hosts "
                              "at (PLATFORM=none takes it away); other platforms' floors are kept")
    command.add_argument("--out", type=Path)
    command = commands.add_parser("sign")
    command.add_argument("--key", type=Path, required=True)
    command.add_argument("document", type=Path)
    command = commands.add_parser("verify")
    command.add_argument("--public-key", help="a public key's 64 hex digits, in place of delta_key.h's")
    command.add_argument("--last-epoch", type=int, default=255,
                         help="--public-key's last epoch (delta_key.h: the primary's 0, the recovery key's 255)")
    command.add_argument("document", type=Path)
    command = commands.add_parser("next-serial")
    command.add_argument("--from", dest="previous", type=Path, help="the table published now (none: the first)")
    command.add_argument("--new-epoch", action="store_true", help="the next epoch's first (the recovery key's)")
    command = commands.add_parser("keygen")
    command.add_argument("--out", type=Path, required=True)
    arguments = parser.parse_args()

    try:
        if arguments.command == "make":
            previous = parse(arguments.previous.read_bytes()) if arguments.previous else None
            if previous and arguments.serial <= previous["serial"]:
                raise TableError(f"serial {arguments.serial} is not newer than {previous['serial']}")
            rows = dict(parse_row(row) for row in arguments.row)
            take_back = dict(parse_row(row) for row in arguments.take_back)
            layouts = [parse_layout(layout) for layout in arguments.layout]
            hosting = [parse_hosting(text) for text in arguments.hosting]
            requires = [parse_requires(text) for text in arguments.requires]
            floors = [parse_floor(text) for text in arguments.floor]
            document = make(arguments.serial, arguments.issued, previous, rows, take_back, layouts, hosting, requires,
                            floors)
            if arguments.out:
                arguments.out.write_bytes(document)
            else:
                sys.stdout.write(document.decode())
        elif arguments.command == "sign":
            document = arguments.document.read_bytes()
            parse(document, wire())
            signature = sign_bytes(arguments.key, document)
            if not verify_bytes(public_key(arguments.key), document, signature):
                raise SystemExit("openssl's signature does not verify")
            Path(f"{arguments.document}.sig").write_text(signature.hex() + "\n")
            print(f"{arguments.document}.sig")
        elif arguments.command == "verify":
            keys = [bytes.fromhex(arguments.public_key)] if arguments.public_key else header_keys()
            epochs = [arguments.last_epoch] if arguments.public_key else header_last_epochs()
            if not keys or any(len(key) != 32 for key in keys):
                print("no key in delta_key.h: give --public-key", file=sys.stderr)
                return 1
            table = check(arguments.document.read_bytes(), Path(f"{arguments.document}.sig").read_text(), keys,
                          epochs)
            row = table["wires"].get(wire())
            print(f"{arguments.document}: signed, serial {table['serial']} (epoch {epoch(table['serial'])}); "
                  f"{wire()}: {row or 'no row'}")
            floors = table.get("platform_floors") or {}
            if floors:
                print("platform floors: " + ", ".join(f"{platform} {row['network']}"
                                                      for platform, row in floors.items()))
            missing = missing_protections(row or {})
            if missing:
                print(f"this build hosts no more than its own {built_in()['announce']} by it: it lacks the host "
                      f"protection{'s' if len(missing) > 1 else ''} {', '.join(missing)}")
        elif arguments.command == "next-serial":
            previous = parse(arguments.previous.read_bytes())["serial"] if arguments.previous else 0
            print(next_serial(previous, arguments.new_epoch))
        else:
            key = keygen(arguments.out)
            print(f"private key: {arguments.out} (keep it out of every repository: a CI secret)")
            print(f"public key: {key.hex()}")
            print("for port/linux/src/delta_key.h:")
            print(c_array(key))
    except TableError as error:
        print(f"not a legacy table: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
