"""The test oracle of our client's reader of a Custom Edition 1.0.10 server's
payloads (port/linux/src/ce_reader.c, ce_deltas.c): the same reading,
written again here on its own, and a writer of random payloads that follow
the same rules.

Each payload read comes out as lines (port/linux/tests/ce_reader_dump.c
prints the C reader's the same way): "m <hex>" a data packet, "d <type>
<partial> <entry>/<entries>" and a field per line ("f <form> <numbers>")
for a delta, "s" the game settings, "k <count> <slots and values>" the
server's keep-alive, "p <mode>" the game's end, "u <type> <partial>" a
delta not read, then "end <count>" or "error".

The deltas' fields are Kornner Studios' OpenSauce
Halo1_CE.message_delta_definitions.xml (GPL-3.0); how each kind of field
is sent is in port/linux/src/ce_deltas.h.

    python3 tools/ce_delta_oracle.py --random 2000 --dump BINARY
        random payloads, read here and by the C reader: the same
    python3 tools/ce_delta_oracle.py --pcap CAPTURE... [--dump BINARY]
        each server payload of our own captures (a client joining a
        Custom Edition server on the loopback address; the server is the
        side on port 2312, or --server-port), decrypted, read to its end

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
"""
import argparse
import random
import struct
import subprocess
import sys
from pathlib import Path

# each delta: its name, then its header's and its body's field types
DEFS = {
    0: ("object_deletion", [], ["object_index"]),
    1: ("projectile_update", ["object_index", "integer_small", "integer_small", "boolean"],
        ["locality_reference_position", "translational_velocity"]),
    2: ("equipment_update", ["object_index", "integer_small", "integer_small", "boolean"],
        ["point3d", "translational_velocity", "angular_velocity"]),
    3: ("weapon_update", ["object_index", "integer_small", "integer_small", "boolean"],
        ["point3d", "translational_velocity", "integer_medium", "integer_medium", "fixed_width_6bits"]),
    4: ("biped_update", ["object_index", "integer_small", "integer_small", "boolean", "boolean"],
        ["grenade_counts", "fixed_width_3bits", "fixed_width_6bits", "boolean"]),
    5: ("vehicle_update", ["integer_small", "integer_small", "object_index", "time", "boolean"],
        ["boolean", "locality_reference_position", "translational_velocity", "angular_velocity",
         "fixed_width_normal_8bit", "fixed_width_normal_8bit"]),
    6: ("hud_add_item", [], ["definition_index", "integer_small", "integer_medium"]),
    7: ("player_create", [], ["integer_small", "integer_large", "player_index", "integer_large"]),
    8: ("player_spawn", [], ["player_index", "object_index", "integer_large", "object_index", "integer_medium",
                             "object_index", "object_index", "object_index", "object_index", "integer_medium",
                             "integer_medium", "integer_medium"]),
    9: ("player_exit_vehicle", [], ["object_index", "boolean"]),
    10: ("player_set_action_result", [], ["player_index", "integer_large", "object_index", "integer_medium",
                                          "integer_medium", "object_index"]),
    11: ("player_effect_start", [], ["integer_large", "object_index", "damage_data_flags", "vector3d", "real",
                                     "real"]),
    12: ("unit_kill", [], ["object_index"] + ["boolean"] * 7 + ["integer_medium", "real", "vector2d",
                                                                 "integer_large"]),
    13: ("client_game_update", ["update_id"],
         ["update_tick_count", "control_flags", "real", "real", "digital_throttle", "fixed_width_1bit",
          "fixed_width_weapon_index", "fixed_width_grenade_index", "integer_medium"]),
    14: ("player_handle_powerup", [], ["player_index", "integer_medium", "integer_medium"]),
    15: ("hud_chat", [], ["integer_small", "integer_small", "hud_chat_message_ptr"]),
    16: ("slayer_update", [], ["slayer_score_array", "slayer_score_array"]),
    17: ("ctf_update", ["integer_large"], ["ctf_score_array", "integer_small"]),
    18: ("oddball_update", [], ["oddball_score_array"] * 3),
    19: ("king_update", [], ["king_score_array", "integer_large"]),
    20: ("race_update", [], ["race_score_array"] * 3 + ["integer_large", "integer_large"]),
    21: ("player_score_update", ["player_index"], ["integer_medium"] * 14 + ["integer_large", "boolean", "real"]),
    22: ("game_engine_change_mode", [], ["integer_large"]),
    23: ("game_engine_map_reset", [], ["boolean"]),
    24: ("multiplayer_hud_message", [], ["player_index", "integer_large", "integer_large"]),
    25: ("multiplayer_sound", [], ["integer_large"]),
    26: ("team_change", [], ["integer_small", "integer_small"]),
    27: ("unit_drop_current_weapon", [], ["object_index", "object_index", "boolean"]),
    28: ("vehicle_new", [], ["definition_index", "object_index", "integer_medium", "player_index", "object_index",
                             "object_index", "object_index", "object_index", "object_index", "integer_small",
                             "point3d", "fixed_width_normal_8bit", "fixed_width_normal_8bit",
                             "translational_velocity", "angular_velocity"]),
    29: ("biped_new", [], ["definition_index", "object_index", "integer_medium", "player_index", "object_index",
                           "fixed_width_normal_8bit", "fixed_width_normal_8bit", "object_change_colors", "boolean",
                           "fixed_width_6bits", "integer_small", "point3d", "translational_velocity",
                           "grenade_counts", "fixed_width_3bits", "fixed_width_6bits", "boolean"]),
    30: ("projectile_new", [], ["definition_index", "object_index", "integer_medium", "player_index",
                                "object_index", "fixed_width_normal_8bit", "fixed_width_normal_8bit",
                                "angular_velocity", "integer_small", "locality_reference_position",
                                "translational_velocity"]),
    31: ("equipment_new", [], ["definition_index", "object_index", "integer_medium", "player_index", "object_index",
                               "integer_large", "fixed_width_normal_8bit", "fixed_width_normal_8bit", "integer_small",
                               "point3d", "translational_velocity", "angular_velocity"]),
    32: ("weapon_new", [], ["definition_index", "object_index", "integer_medium", "player_index", "object_index",
                            "integer_large", "fixed_width_normal_8bit", "fixed_width_normal_8bit", "integer_small",
                            "point3d", "translational_velocity", "integer_medium", "integer_medium",
                            "fixed_width_6bits", "integer_medium", "integer_medium"]),
    33: ("game_settings_update", [], ["network_game_name", "network_map", "game_variant", "integer_small",
                                      "integer_small", "integer_medium", "integer_medium", "network_game_players",
                                      "integer_large", "integer_large", "integer_large"]),
    34: ("parameters_protocol", [], ["integer_small", "parameters_protocol_array"]),
    35: ("local_player_update", [], ["local_player_update_sequence_number", "update_id", "point3d"]),
    36: ("local_player_vehicle_update", [], ["local_player_update_sequence_number", "update_id", "object_index",
                                             "locality_reference_position", "translational_velocity",
                                             "angular_velocity", "fixed_width_normal_8bit",
                                             "fixed_width_normal_8bit"]),
    37: ("remote_player_action_update", ["player_index", "update_id", "remote_player_action_update_baseline_id"],
         ["update_tick_count", "control_flags", "fixed_width_normal_8bit", "digital_throttle", "fixed_width_1bit",
          "fixed_width_weapon_index", "fixed_width_grenade_index"]),
    38: ("super_remote_players_action_update",
         ["player_index", "update_id", "remote_player_action_update_baseline_id"],
         ["update_tick_count", "control_flags", "fixed_width_normal_8bit", "digital_throttle", "fixed_width_1bit",
          "fixed_width_weapon_index", "fixed_width_grenade_index"]),
    39: ("remote_player_position_update", ["player_index", "update_id", "remote_player_update_sequence_number"],
         ["locality_reference_position"]),
    40: ("remote_player_vehicle_update", ["player_index", "update_id", "remote_player_update_sequence_number"],
         ["object_index", "locality_reference_position", "translational_velocity", "angular_velocity",
          "fixed_width_normal_8bit", "fixed_width_normal_8bit"]),
    41: ("remote_player_total_update_biped",
         ["player_index", "update_id", "remote_player_action_update_baseline_id",
          "remote_player_update_sequence_number"],
         ["update_tick_count", "control_flags", "fixed_width_normal_8bit", "digital_throttle", "fixed_width_1bit",
          "fixed_width_weapon_index", "fixed_width_grenade_index", "locality_reference_position"]),
    42: ("remote_player_total_update_vehicle",
         ["player_index", "update_id", "remote_player_action_update_baseline_id",
          "remote_player_update_sequence_number"],
         ["update_tick_count", "control_flags", "fixed_width_normal_8bit", "digital_throttle", "fixed_width_1bit",
          "fixed_width_weapon_index", "fixed_width_grenade_index", "object_index", "locality_reference_position",
          "translational_velocity", "angular_velocity", "fixed_width_normal_8bit", "fixed_width_normal_8bit"]),
    43: ("weapon_start_reload", [], ["object_index", "integer_medium", "integer_medium", "integer_medium"]),
    44: ("weapon_ammo_pickup_mid_reload", [], ["object_index", "integer_medium", "integer_medium"]),
    45: ("weapon_finish_reload", [], ["object_index", "integer_medium", "integer_medium", "integer_medium"]),
    46: ("weapon_cancel_reload", [], ["object_index", "integer_medium", "integer_medium", "integer_medium"]),
    47: ("netgame_equipment_new", [], ["object_index", "integer_large", "integer_medium"]),
    48: ("projectile_detonate", [], ["object_index", "point3d"]),
    49: ("item_accelerate", [], ["object_index", "real", "fixed_width_normal_16bit"]),
    50: ("damage_dealt", [], ["object_index", "fixed_width_6bits", "boolean"]),
    51: ("projectile_attach", [], ["object_index", "object_index", "integer_medium"]),
    52: ("client_to_server_pong", [], ["integer_small"]),
    53: ("super_ping_update", [], ["integer_small", "integer_large"]),
    54: ("sv_motd", [], ["motd_text"]),
    55: ("rcon_request", [], ["rcon_password", "rcon_command"]),
    56: ("rcon_response", [], ["rcon_response"]),
}

BITS = dict(object_index=9, player_index=5, integer_small=8, integer_medium=16, integer_large=32, boolean=1,
            real=32, definition_index=32, time=32, update_id=6, update_tick_count=5, control_flags=10,
            damage_data_flags=8, digital_throttle=4, fixed_width_1bit=1, fixed_width_weapon_index=3,
            fixed_width_grenade_index=2, fixed_width_3bits=3, fixed_width_6bits=6, grenade_counts=6,
            local_player_update_sequence_number=5, remote_player_update_sequence_number=3,
            remote_player_action_update_baseline_id=1)
POINT = dict(point3d=3, vector3d=3, vector2d=2)
ARRAY = dict(slayer_score_array=16, ctf_score_array=2, oddball_score_array=16, king_score_array=16,
             race_score_array=16, object_change_colors=12, parameters_protocol_array=64)
# (characters at most, a character's bits)
TEXT = dict(hud_chat_message_ptr=(255, 16), motd_text=(255, 8), rcon_password=(8, 8), rcon_command=(64, 8),
            rcon_response=(80, 8))
VELOCITY = ("translational_velocity", "angular_velocity")
POSITION = "locality_reference_position"
# (each angle's bits in the compact motion; 20 otherwise)
NORMAL = dict(fixed_width_normal_8bit=8, fixed_width_normal_16bit=16)
SETTINGS = ("network_game_name", "network_map", "game_variant", "network_game_players")
SUPER = (38, 53)
FORM_WHOLE, FORM_ZERO, FORM_OFFSET, FORM_SOME = 1, 2, 3, 4
PACKET_SIZE = 1400


class Broken(Exception):
    """a payload that breaks a rule (or runs out)"""


class Reader:
    def __init__(self, data):
        self.data = data
        self.position = 0

    def left(self):
        return len(self.data) * 8 - self.position

    def get(self, count):
        if count > self.left():
            raise Broken()
        value = 0
        for index in range(count):
            bit = self.position + index
            value |= ((self.data[bit >> 3] >> (bit & 7)) & 1) << index
        self.position += count
        return value


def width_for(most):
    return most.bit_length()


def readable(kind):
    return not any(field in SETTINGS for field in DEFS[kind][1] + DEFS[kind][2])


def read_field(reader, field, partial, compact):
    """(form, numbers, sent): sent only for FORM_SOME"""
    if field in BITS:
        return FORM_WHOLE, [reader.get(BITS[field])], None
    if field in POINT or field in ARRAY:
        count = POINT.get(field) or ARRAY[field]
        if partial:
            sent = [reader.get(1) for _ in range(count)]
            return FORM_SOME, [reader.get(32) if bit else 0 for bit in sent], sent
        return FORM_WHOLE, [reader.get(32) for _ in range(count)], None
    if field in VELOCITY:
        if not partial and reader.get(1):
            return FORM_ZERO, [0, 0, 0], None
        width = 16 if compact else 31
        return FORM_WHOLE, [reader.get(width) for _ in range(3)], None
    if field == POSITION:
        if partial and not reader.get(1):
            numbers = []
            for _ in range(3):
                sign = reader.get(1)
                numbers.append(sign << 9 | reader.get(9))
            return FORM_OFFSET, numbers, None
        width = 25 if compact else 31
        return FORM_WHOLE, [reader.get(width) for _ in range(3)], None
    if field in NORMAL:
        width = NORMAL[field] if compact else 20
        return FORM_WHOLE, [reader.get(width), reader.get(width)], None
    if field in TEXT:
        most, character = TEXT[field]
        length = reader.get(width_for(most))
        if length > most:
            raise Broken()
        return FORM_WHOLE, [reader.get(character) for _ in range(length)], None
    raise KeyError(field)


def read_delta(reader, kind, partial, compact, lines, entry, entries):
    name, header, body = DEFS[kind]
    sent = [1] * len(header) + ([reader.get(1) for _ in body] if partial else [1] * len(body))
    out = [f"d {kind} {partial} {entry}/{entries}"]
    for index, field in enumerate(header + body):
        if not sent[index]:
            out.append("f 0")
            continue
        form, numbers, some = read_field(reader, field, partial and index >= len(header), compact)
        line = f"f {form} " + ",".join(map(str, numbers))
        if some is not None:
            line += " " + "".join(map(str, some))
        out.append(line)
    lines.extend(out)


def read_settings(reader):
    def text(most, character):
        length = reader.get(width_for(most))
        if length > most:
            raise Broken()
        reader.get(character * length)

    text(64, 16)
    reader.get(32)
    text(128, 8)
    text(24, 16)
    reader.get(32)
    for width in (1, 8, 8, 8, 9, 32, 1, 8, 8, 8, 32, 32, 32, 32, 32, 32, 32, 32, 32, 32, 8, 32, 1, 32):
        reader.get(width)
    for _ in range(56):
        reader.get(8)
    for width in (1, 8, 8, 16, 16):
        reader.get(width)
    for _ in range(16):
        text(12, 16)
        for width in (16, 16, 8, 8, 8, 8):
            reader.get(width)
    for _ in range(3):
        reader.get(32)


def read_payload(payload, compact=0):
    """the lines a payload reads as (the dump's own)"""
    lines = []
    if not payload or len(payload) > PACKET_SIZE:
        return ["error"]
    reader = Reader(payload)
    try:
        if reader.get(11) != len(payload):
            return ["error"]
    except Broken:
        return ["error"]
    count = 0
    try:
        while reader.left() >= 8:
            if not reader.get(1):
                size = (reader.get(16) >> 4) - 2
                if size < 2 or size * 8 > reader.left():
                    raise Broken()
                lines.append("m " + bytes(reader.get(8) for _ in range(size)).hex())
                count += 1
                continue
            partial = reader.get(1)
            kind = reader.get(6)
            if kind == 33 and not partial:
                read_settings(reader)
                lines.append("s")
            elif kind == 53 and not partial:
                entries = reader.get(4) + 1
                pairs = [(reader.get(8), reader.get(32)) for _ in range(entries)]
                lines.append(f"k {entries} " + " ".join(f"{slot}:{value}" for slot, value in pairs))
            elif kind == 22 and not partial:
                lines.append(f"p {reader.get(32)}")
            elif kind in DEFS and readable(kind):
                entries = reader.get(4) + 1 if kind in SUPER else 1
                for entry in range(entries):
                    read_delta(reader, kind, partial, compact, lines, entry, entries)
            else:
                lines.append(f"u {kind} {partial}")
                break
            count += 1
    except Broken:
        return lines + ["error"]
    return lines + [f"end {count}"]


# ---------- random payloads, following the same rules

class Writer:
    def __init__(self):
        self.bits = []

    def put(self, value, count):
        for index in range(count):
            self.bits.append((value >> index) & 1)

    def payload(self, rng):
        data = bytearray((len(self.bits) + 7) // 8)
        for index, bit in enumerate(self.bits):
            data[index >> 3] |= bit << (index & 7)
        # (the padding is anything: the retail server's is what its buffer held)
        spare = len(data) * 8 - len(self.bits)
        if spare:
            data[-1] |= (rng.getrandbits(spare) << (8 - spare)) & 0xff
        return bytes(data)


def write_field(writer, rng, field, partial, compact, broken):
    if field in BITS:
        writer.put(rng.getrandbits(BITS[field]), BITS[field])
    elif field in POINT or field in ARRAY:
        count = POINT.get(field) or ARRAY[field]
        sent = [rng.getrandbits(1) for _ in range(count)] if partial else [1] * count
        if partial:
            for bit in sent:
                writer.put(bit, 1)
        for bit in sent:
            if bit:
                writer.put(rng.getrandbits(32), 32)
    elif field in VELOCITY:
        width = 16 if compact else 31
        if not partial:
            zero = rng.random() < 0.3
            writer.put(zero, 1)
            if zero:
                return
        for _ in range(3):
            writer.put(rng.getrandbits(width), width)
    elif field == POSITION:
        width = 25 if compact else 31
        if partial:
            whole = rng.random() < 0.5
            writer.put(whole, 1)
            if not whole:
                for _ in range(3):
                    writer.put(rng.getrandbits(10), 10)
                return
        for _ in range(3):
            writer.put(rng.getrandbits(width), width)
    elif field in NORMAL:
        width = NORMAL[field] if compact else 20
        writer.put(rng.getrandbits(width * 2), width * 2)
    elif field in TEXT:
        most, character = TEXT[field]
        length = rng.randrange(min(most, 40) + 1)
        if broken and rng.random() < 0.1:
            # (longer than its field holds, where the width lets it)
            length = min((1 << width_for(most)) - 1, most + 1 + rng.randrange(4))
        writer.put(length, width_for(most))
        for _ in range(min(length, most)):
            writer.put(rng.randrange(0x20, 0x7f), character)
    else:
        raise KeyError(field)


def random_payload(rng, compact, broken=False):
    """a payload of random messages and deltas (broken: maybe cut short,
    maybe a text too long, maybe a type past the definitions)"""
    writer = Writer()
    writer.put(0, 11)
    for _ in range(rng.randrange(1, 6)):
        if len(writer.bits) > 8 * (PACKET_SIZE - 300):
            break
        if rng.random() < 0.15:
            size = rng.randrange(2, 24)
            writer.put(0, 1)
            writer.put((size + 2) << 4 | rng.getrandbits(4), 16)
            for _ in range(size):
                writer.put(rng.getrandbits(8), 8)
            continue
        kind = rng.choice([kind for kind in DEFS if readable(kind)] + [22, 53, 57, 63] if broken else
                          [kind for kind in DEFS if readable(kind)])
        partial = rng.getrandbits(1)
        writer.put(1, 1)
        writer.put(partial, 1)
        writer.put(kind, 6)
        if kind not in DEFS:
            break
        if kind == 22 and not partial:
            writer.put(rng.getrandbits(32), 32)
            continue
        entries = 1
        if kind in SUPER:
            entries = rng.randrange(1, 17)
            writer.put(entries - 1, 4)
        if kind == 53 and not partial:
            for _ in range(entries):
                writer.put(rng.getrandbits(40), 40)
            continue
        name, header, body = DEFS[kind]
        for _ in range(entries):
            sent = [rng.getrandbits(1) for _ in body] if partial else [1] * len(body)
            if partial:
                for bit in sent:
                    writer.put(bit, 1)
            for index, field in enumerate(header + body):
                if index < len(header) or sent[index - len(header)]:
                    write_field(writer, rng, field, partial and index >= len(header), compact, broken)
    data = bytearray(writer.payload(rng))
    if broken and rng.random() < 0.3 and len(data) > 3:
        data = data[:rng.randrange(2, len(data))]
    if len(data) > PACKET_SIZE:
        data = data[:PACKET_SIZE]
    # (the length in the first 11 bits)
    data[0] = len(data) & 0xff
    data[1] = (data[1] & 0xf8) | (len(data) >> 8 & 7)
    return bytes(data)


# ---------- the C reader's lines (port/linux/tests/ce_reader_dump.c)

def dump(binary, payloads):
    """each payload's lines from the C reader (payloads: (compact, bytes))"""
    text = "".join(f"{compact} {payload.hex()}\n" for compact, payload in payloads)
    result = subprocess.run([str(binary)], input=text, capture_output=True, text=True, timeout=600)
    if result.returncode != 0:
        raise RuntimeError(result.stderr)
    out, lines = [], []
    for line in result.stdout.splitlines():
        if line == "=":
            out.append(lines)
            lines = []
        else:
            lines.append(line)
    return out


def compare(binary, payloads):
    """payloads whose C lines differ from the oracle's: (index, oracle, C)"""
    theirs = dump(binary, payloads) if binary else None
    differences = []
    for index, (compact, payload) in enumerate(payloads):
        ours = read_payload(payload, compact)
        if theirs is not None and (index >= len(theirs) or theirs[index] != ours):
            differences.append((index, ours, theirs[index] if index < len(theirs) else None))
    return differences


# ---------- our own captures (the server's payloads, decrypted)

def server_payloads(path, server_port):
    """(compact, payload) of each of the server's payloads in a capture: the
    key agreed in the capture's handshake, the cipher (tools/test_ce_joins.py)"""
    sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
    from tools.test_ce_joins import open_sealed, tea_key

    data = Path(path).read_bytes()
    little = struct.unpack("<I", data[:4])[0] in (0xA1B2C3D4, 0xA1B23C4D)
    order = "<" if little else ">"
    link = struct.unpack(order + "I", data[20:24])[0]
    skip = {1: 14, 0: 4, 113: 16, 276: 20}.get(link, 0)
    offset, key, client_value, compact = 24, None, None, 0
    while offset + 16 <= len(data):
        _, _, captured, _ = struct.unpack(order + "IIII", data[offset:offset + 16])
        packet = data[offset + 16 + skip:offset + 16 + captured]
        offset += 16 + captured
        if not packet or packet[0] >> 4 != 4 or packet[9] != 17:
            continue
        header = (packet[0] & 15) * 4
        source, _ = struct.unpack(">HH", packet[header:header + 4])
        udp = packet[header + 8:]
        if udp[:3] == b"\xfe\xfe\x03" and len(udp) >= 59:
            client_value, key = int.from_bytes(udp[39:55], "big"), None
            continue
        if udp[:3] == b"\xfe\xfe\x04" and client_value:
            exponent = next(e for e in range(65537) if pow(3, e, 65537) == client_value)
            key = tea_key(pow(int.from_bytes(udp[7:23], "big"), exponent, 65537))
            continue
        if not key or source != server_port:
            continue
        if udp[:2] == b"\xfe\xfe":
            if udp[2] == 0:
                body = udp[7:]
            elif udp[2:4] == b"\xfe\xfe":
                body = udp[2:]
            else:
                continue
        else:
            body = udp
        try:
            payload = open_sealed(key, body)
        except AssertionError:
            continue
        # (the new client challenge, message 4: byte 9 says compact motion)
        for line in read_payload(payload, compact):
            if line.startswith("m 01") and line.endswith("04") and len(line) >= 2 + 2 * 20:
                compact = int(int(line[2 + 18:2 + 20], 16) == 1)
        yield compact, payload


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--random", type=int, default=0, help="random payloads to compare")
    parser.add_argument("--seed", type=int, default=1)
    parser.add_argument("--pcap", nargs="*", default=[])
    parser.add_argument("--server-port", type=int, default=2312)
    parser.add_argument("--dump", help="port/linux/tests/ce_reader_dump.c, built")
    options = parser.parse_args()
    failed = False
    if options.random:
        rng = random.Random(options.seed)
        payloads = [(index & 1, random_payload(rng, index & 1, broken=index % 3 == 0))
                    for index in range(options.random)]
        differences = compare(options.dump, payloads)
        print(f"random: {len(payloads)} payloads, {len(differences)} read differently")
        failed |= bool(differences)
    for path in options.pcap:
        payloads = list(server_payloads(path, options.server_port))
        ends = sum(read_payload(payload, compact)[-1].startswith("end") for compact, payload in payloads)
        unread = sum(any(line.startswith("u ") for line in read_payload(payload, compact))
                     for compact, payload in payloads)
        differences = compare(options.dump, payloads) if options.dump else []
        print(f"{Path(path).name}: {len(payloads)} server payloads, {ends} read to the end, {unread} with a "
              f"delta not read, {len(differences)} read differently by the C reader")
        failed |= ends != len(payloads) or unread or bool(differences)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
